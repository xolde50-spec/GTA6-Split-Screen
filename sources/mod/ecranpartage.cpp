// Écran partagé, le joueur 2 : un mod ViceHook qui le fait apparaître, le fait bouger avec la manette 2 et tient sa caméra.
// Notre Tequila modifié donne la manette 2 et dessine la vue du joueur 2 (tequila-pc/src/engine/second_player.rs, twoviews.rs).
//
// Copyright (C) 2026 xolde. GPL-3.0-or-later.
// La marche (cap et allure corrigés à chaque image, ordre redonné de loin en loin) et la caméra d'épaule suivent la méthode de TwinPort
// (plugin/story_probe.cpp, GPL-3.0-or-later), qui reprend lui-même 4PlayersCoop ; la conduite, la visée et les cadences de tir aussi. Le sosie de
// l'autre héros, l'entrée en voiture et la roue viennent de l'idée de Friendzone (MIT).
#include "natives.h"
#include "armes.inc"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

// ---- Ce que Tequila donne -----------------------------------------------------------------------------------------------------------------

struct Pad {
    uint32_t there, buttons, pressed;
    float lt, rt, lx, ly, rx, ry;
};
struct Camera {
    float right[3], forward[3], up[3], at[3], degrees;
};
using PadFn = int(WINAPI*)(Pad*);
using CameraFn = int(WINAPI*)(const Camera*);
using SettingFn = int(WINAPI*)(const char*, const char*);
using MenuFn = void(WINAPI*)(int);
PadFn padOf;
CameraFn looksFrom;
SettingFn setting;  // ces deux-là manquent à un Tequila plus ancien : le menu garde le reste
using MapFn = int(WINAPI*)();
MapFn mapShown;    // la vraie mini-carte est à l'écran
MapFn stopped;     // un menu du jeu couvre tout l'écran
MenuFn menuOpen;   // le jeu ne reçoit plus rien tant que le menu est ouvert
HMODULE g_module;

enum : uint32_t { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kStart = 0x10, kView = 0x20, kL3 = 0x40, kR3 = 0x80, kLB = 0x100, kRB = 0x200, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000 };

constexpr uint64_t kModelJason = 0xFBF1DAE41545B75Dull, kModelLucia = 0x6B13B6B43F959856ull;
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr float kPi = 3.14159265f;

FILE* g_log;
void say(const char* format, ...) {
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    std::vfprintf(g_log, format, args);
    va_end(args);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

double seconds() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER v; QueryPerformanceFrequency(&v); return v; }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return double(now.QuadPart) / double(f.QuadPart);
}

bool finite(Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
float wrap(float a) { return std::remainder(a, 2 * kPi); }
float towards(float rate, float dt) { return 1.0f - std::exp(-rate * dt); }
float distance(Vector3 a, Vector3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// Les textes à l'écran : en français si le jeu est lancé en français, sinon en anglais.
bool french() {
    static const bool is = [] {
        char said[8]{};
        return !GetEnvironmentVariableA("LARP_LANGUAGE", said, sizeof(said)) || !_strnicmp(said, "fr", 2);
    }();
    return is;
}
const char* T(const char* fr, const char* en) { return french() ? fr : en; }

#include "affichage.inc"
#include "actions.inc"
#include "images.inc"

// ---- La caméra du joueur 2 ----------------------------------------------------------------------------------------------------------------

struct Shoulder {
    bool placed = false;
    float yaw = 0, pitch = 0.18f, radius = 3.4f, want = 3.4f, degrees = 50;
    Vector3 look{};
    int probe = 0;
    float lens = 50, idle = 0, side = 0.35f, reach = 3.4f;
    static constexpr float scale = 1.4f;  // la vue la plus éloignée
    // Ses trois vues, comme dans le jeu : flèche du bas tenue et X. À pied et en véhicule, chacune la sienne ; la plus éloignée par défaut.
    static inline int view[2]{2, 2};
    static constexpr float kViews[3]{0.75f, 1.05f, scale};
    Vector3 from{}, ahead{0, 1, 0}, end{};  // d'où elle regarde, vers où, et ce qui est au milieu de l'image
    int aimed = 0;
    static constexpr float kFar = 3.4f, kHead = 0.62f, kInCar = 7.2f, kAiming = 2.5f, kHeadAiming = 0.44f;
    float high = kHead, kick = 0;  // la hauteur regardée ; le recul de l'arme, qui retombe
    Entity what{};                 // ce que le milieu de l'image touche
    bool person = false;
    double changeAt = 0;  // le décor derrière lui a changé depuis
    bool nearer = false;
    Vector3 before{};     // où il était au passage d'avant
    float gone[3]{};      // son avance et la durée entre deux passages, lissées
    Entity rode{};        // ce dans quoi il était
    float ease[2]{};      // monté ou descendu : la caméra glisse de l'un à l'autre

    void behind(Vector3 at, float heading) {
        yaw = heading;
        look = at;
        look.z += kHead;
        before = look;
        gone[0] = gone[1] = gone[2] = ease[0] = ease[1] = 0;
        placed = true;
        radius = want = kFar;
    }
    // Le mur entre la tête et la caméra : demandé une image, lu une autre (le test immédiat peut figer le jeu, d'après TwinPort).
    void walls(Entity ignored, Vector3 full, float least) {
        if (probe) {
            alignas(16) uint64_t hit[2]{}, end[2]{}, normal[2]{}, entity[2]{};
            const int status = int(SHAPETEST::GET_SHAPE_TEST_RESULT(probe, Any(hit), Any(end), Any(normal), Any(entity), FALSE));
            if (status == 1) return;
            probe = 0;
            if (status == 2) {
                Entity what{entity[0], entity[1]};
                Vector3 at;
                std::memcpy(&at, end, 12);
                const bool wall = (hit[0] & 0xFF) && finite(at) && !(what.valid() && (ENTITY::IS_ENTITY_A_PED(what) || (ENTITY::IS_ENTITY_A_VEHICLE(what) && ENTITY::GET_ENTITY_SPEED(what) > 0.5f)));
                const float room = wall ? std::clamp(distance(look, at) - 0.35f, std::min(least, reach), reach) : reach;
                // Un poteau qui passe ne compte pas : il faut que ça dure, pour avancer comme pour reculer.
                const double t = seconds();
                if (std::fabs(room - want) < 0.05f) changeAt = 0;
                else if (!changeAt || (room < want) != nearer) changeAt = t, nearer = room < want;
                if (!changeAt || t - changeAt > (nearer ? 0.12 : 0.35)) want = room;
            }
        }
        probe = SHAPETEST::START_SHAPE_TEST_LOS_PROBE(look, full, -1, ignored, 4);
    }
    // Ce que le milieu de l'image touche : là va la balle.
    void sees(Entity ignored) {
        const Vector3 away{from.x + ahead.x * 200, from.y + ahead.y * 200, from.z + ahead.z * 200};
        if (aimed) {
            alignas(16) uint64_t hit[2]{}, at[2]{}, normal[2]{}, entity[2]{};
            const int status = int(SHAPETEST::GET_SHAPE_TEST_RESULT(aimed, Any(hit), Any(at), Any(normal), Any(entity), FALSE));
            if (status == 1) return;
            aimed = 0;
            Vector3 there;
            std::memcpy(&there, at, 12);
            touched = status == 2 && (hit[0] & 0xFF) && finite(there);
            what = touched ? Entity{entity[0], entity[1]} : Entity{};
            person = what.valid() && ENTITY::DOES_ENTITY_EXIST(what) && ENTITY::IS_ENTITY_A_PED(what) && !ENTITY::IS_ENTITY_DEAD(what);
            deep = touched ? distance(from, there) : 200.0f;
        }
        const float skip = radius + 0.4f;  // pas ce qui est entre la caméra et le joueur
        const Vector3 nearby{from.x + ahead.x * skip, from.y + ahead.y * skip, from.z + ahead.z * skip};
        aimed = SHAPETEST::START_SHAPE_TEST_LOS_PROBE(nearby, away, -1, ignored, 7);
        end = Vector3{from.x + ahead.x * deep, from.y + ahead.y * deep, from.z + ahead.z * deep};
    }
    float deep = 200;
    bool touched = false;

    enum How { kOnFoot, kAims, kRides };
    // `heading` : celui de la voiture, que la caméra suit quand le stick se repose.
    // `ride` : ce dans quoi il est assis, `big` si c'est un camion ou un bus.
    void follows(Ped ped, Vector3 at, const Pad& pad, float dt, How how, float heading, Entity ride = Entity{}, bool big = false) {
        const auto curve = [](float v) { return std::fabs(v) < 0.12f ? 0.0f : std::copysign((std::fabs(v) - 0.12f) / 0.88f, v) * std::fabs(v); };
        // En visant, le stick est plus fin, et encore plus sur quelqu'un.
        const float slow = how == kAims ? person ? 0.30f : 0.48f : 1.0f;
        kick -= kick * towards(9, dt);
        const float yawWas = yaw, pitchWas = pitch;
        yaw = wrap(yaw - curve(pad.rx) * 3.2f * slow * dt);
        pitch = std::clamp(pitch - curve(pad.ry) * 2.0f * slow * dt, how == kRides ? -0.25f : -0.75f, 1.20f);
        idle = std::fabs(pad.rx) + std::fabs(pad.ry) > 0.24f ? 0 : idle + dt;
        if (how == kRides && idle > 1.0f) {
            yaw = wrap(yaw + wrap(heading - yaw) * towards(3.0f, dt));
            pitch += (0.16f - pitch) * towards(1.5f, dt);
        }
        const float away = how == kAims ? kAiming * scale : kViews[view[how == kRides]] * (how == kRides ? big ? 11.0f : kInCar : kFar);
        if (away != reach) want = std::min(want == reach ? away : want, away), reach = away;
        side += ((how == kRides ? 0.0f : how == kAims ? 0.66f : 0.35f) - side) * towards(8, dt);
        lens += ((how == kAims ? degrees * 0.86f : degrees) - lens) * towards(10, dt);
        high += ((how == kAims ? kHeadAiming : kHead) - high) * towards(10, dt);
        at.z += how == kRides ? big ? 1.8f : 0.9f : high;
        const float going = gone[2] > 0.001f ? std::hypot(gone[0], gone[1]) / gone[2] : 0;  // sa vitesse : en avion, il avance de plus de six mètres entre deux passages
        if (distance(at, before) > 6 + going * dt * 2) look = before = at, gone[0] = gone[1] = ease[0] = ease[1] = 0;  // déplacé d'un coup : la caméra ne traverse pas la ville
        if (!(ride == rode)) {
            rode = ride;
            ease[0] += before.x - at.x, ease[1] += before.y - at.y;
            before.x = at.x, before.y = at.y;
        }
        for (float& e : ease) e *= std::exp(-6 * dt);
        // Le retard de la caméra suit sa vitesse, lissée : d'un passage à l'autre elle est fausse (les images n'ont pas toutes la même durée), et l'image tremblait.
        const float rate = how == kRides ? 40.0f : 18.0f, k = towards(7, dt);
        gone[0] += (at.x - before.x - gone[0]) * k, gone[1] += (at.y - before.y - gone[1]) * k, gone[2] += (dt - gone[2]) * k;
        const float behindBy = gone[2] > 0.001f ? 1 / (rate * gone[2]) : 0;
        look.x = at.x - gone[0] * behindBy + ease[0];
        look.y = at.y - gone[1] * behindBy + ease[1];
        // En hauteur, le même retard quelle que soit la durée de l'image.
        const float rateUp = how == kRides ? 20.0f : 10.0f, lag = (at.z - before.z) / dt / rateUp;
        look.z = at.z - lag + (look.z - before.z + lag) * std::exp(-rateUp * dt);
        before = at;
        const bool back = (pad.buttons & kR3) && how != kAims;
        const float turned = back ? wrap((how == kRides ? heading : ENTITY::GET_ENTITY_HEADING(ped)) + 3.14159265f) : yaw;
        const float up_ = std::clamp(pitch - kick, -1.2f, 1.3f);
        const auto posed = [&](float r) { return Pose{look, turned, up_, r, side * (how == kAims ? 1.0f : r / reach), lens}; };
        const auto place = [&](float r) { const Camera at = posed(r).camera(); return Vector3{at.at[0], at.at[1], at.at[2]}; };
        walls(how == kRides ? ride : ped, place(reach + 0.3f), how == kRides ? big ? 6.0f : 3.5f : 0.7f);
        radius += (want - radius) * towards(want < radius ? 14.0f : 4.0f, dt);
        const Pose pose = posed(radius);
        const Camera now = pose.camera();
        from = Vector3{now.at[0], now.at[1], now.at[2]};
        ahead = Vector3{now.forward[0], now.forward[1], now.forward[2]};
        images::tells(&pose, ride.valid() ? ride : Entity(ped), wrap(yaw - yawWas) / dt, (pitch - pitchWas) / dt);
    }
};

// ---- La vue du joueur 1 -------------------------------------------------------------------------------------------------------------------
// À deux, la plus éloignée des trois du jeu par défaut, une fois à pied et une fois en véhicule ; ensuite il en change comme d'habitude. Le jeu ne
// dit pas laquelle est mise : on appuie sur sa commande et on mesure où va la caméra.
struct FirstView {
    bool done[2]{};
    int in = -1, taps = 0, ups = 0, left = -1;  // `left` : appuis qui restent, quand on sait où l'on en est
    double since = 0, at = 0;
    float was = 0;
    void steps(Ped me, bool free, double now) {
        const Vehicle v = Ride::of(me);
        const int where = v.valid();
        if (where != in || !free) {
            if (taps && in >= 0 && where != in) done[in] = true;  // parti au milieu : on ne recommence pas
            if (where != in) taps = ups = 0, left = -1;
            in = where, since = now, at = 0;
            return;
        }
        if (done[in] || now - since < 2 || now < at) return;
        const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), p = v.valid() ? ENTITY::GET_ENTITY_COORDS(v, TRUE) : ENTITY::GET_ENTITY_COORDS(me, TRUE);
        const float gap = distance(c, p);
        if (!finite(c) || !finite(p) || gap > 60 || (!taps && gap < 1.2f)) return ends("vue non changée", gap);  // (par ses yeux : c'est son choix)
        if (taps && left < 0) {
            const float change = gap / std::max(0.1f, was);
            if (change > 1.05f) { if (++ups == 2) return ends("la plus éloignée", gap); }
            else if (change < 0.95f) left = 2;  // revenu à la plus proche
            else if (taps >= 2 && !ups) return ends("la commande n'a rien changé", gap);
        }
        if (!left) return ends("la plus éloignée", gap);
        if (taps >= 6) return ends("pas trouvée", gap);
        say("vue du joueur 1 (%s) : caméra à %.1f m, appui %d", in ? "véhicule" : "à pied", gap, taps + 1);
        for (int i = 0; i < 3; i++) PAD::SET_CONTROL_VALUE_NEXT_FRAME(i, joaat("INPUT_NEXT_CAMERA"), 1.0f);
        was = gap, taps++, at = now + 0.8;
        if (left > 0) left--;
    }
    void ends(const char* how, float gap) {
        say("vue du joueur 1 (%s) : %s, %.1f m", in ? "véhicule" : "à pied", how, gap);
        done[in] = true, taps = ups = 0, left = -1;
    }
} g_firstView;

// ---- Le joueur 2 --------------------------------------------------------------------------------------------------------------------------

struct Player2 {
    Ped ped{};
    Shoulder camera;
    bool moving = false;
    float taskHeading = 0, taskPace = 0, pace = 0;
    double taskAt = 0, jumpAt = 0, stuckSince = 0, notedAt = 0;
    float jumpZ = 0, jumpTop = 0;
    bool jumpTold = true;
    Vector3 stuckAt{};
    bool sprint = false;
    Arms arms;
    Stance stance;
    Toss toss;  // le geste du lancer
    Ride ride;
    Feel feel;
    bool crouched = false, covered = false, climbs = false, pushed = false;
    double pushedAt = 0;
    double downAt = 0, helpedAt = 0;  // à terre depuis ; le joueur 1 est près de lui depuis
    double coveredAt = 0;
    Wheel wheel;
    Hud hud;
    double fightUntil = 0, mapUntil = 0, hurtAt = 0, healAt = 0, going = 0;
    float health = 1;
    const char* why = nullptr;
    Ground ground;  // les armes par terre
    Bombs bombs;    // son C4

    bool here() const { return ped.valid() && ENTITY::DOES_ENTITY_EXIST(ped); }

    // Tout de suite, à pied. Un mort reste où il est, et le jeu l'enlève lui-même.
    void leaves(const char* reason) {
        bombs.clears();
        images::tells(nullptr, Entity{}, 0, 0);
        ride.frees();
        g_armoury.to = Ped{}, g_armoury.busy = false;
        if (here()) {
            Ped gone = ped;
            if (ENTITY::IS_ENTITY_DEAD(ped)) letsGo(gone);
            else {
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped, TRUE, TRUE);
                PED::DELETE_PED(Any(&gone));
            }
        }
        *this = Player2{};
        say("joueur 2 parti : %s", reason);
    }
    static void letsGo(Ped& gone) { ENTITY::SET_PED_AS_NO_LONGER_NEEDED(Any(&gone)); }

    // Descendu d'abord s'il est en voiture : le jeu se fige si l'on supprime quelqu'un d'assis (vu par TwinPort).
    void goes(const char* reason, double now) {
        if (going) return;
        if (!Ride::of(ped).valid() && !ride.entering()) return leaves(reason);
        why = reason;
        going = now;
        ride.frees();
        ride.target = Vehicle{};
        if (const Vehicle v = Ride::of(ped); v.valid()) TASK::TASK_LEAVE_VEHICLE(ped, v, 16, Entity{}, 0, 0);
        else TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
    }
    // Vrai quand il est parti.
    bool gone(double now, float dt) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        const bool sits = Ride::of(ped).valid();
        if (now - going > 0.5 && (!sits || now - going > 4)) {
            if (sits) {  // rien à faire : il reste au jeu, comme un passant
                images::tells(nullptr, Entity{}, 0, 0);
                letsGo(ped);
                *this = Player2{};
                say("joueur 2 laissé dans la voiture");
            } else leaves(why);
            return true;
        }
        camera.follows(ped, at, Pad{}, dt, Shoulder::kOnFoot, 0);
        return false;
    }

    // À côté du joueur 1, à sa droite ; plus loin s'il est en voiture.
    static Vector3 beside(Ped first, float* heading) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(first, TRUE), ahead = ENTITY::GET_ENTITY_FORWARD_VECTOR(first);
        const float side = PED::IS_PED_IN_ANY_VEHICLE(first, FALSE, FALSE, FALSE) ? 2.5f : 1.5f;
        *heading = std::atan2(-ahead.x, ahead.y);
        return Vector3{at.x + ahead.y * side, at.y - ahead.x * side, at.z};
    }

    // Un mur invisible, pour le joueur 2 seulement : à pied, 25 m autour du joueur 1 ; en véhicule, et cinq secondes après, 90 m. Il peut marcher le long,
    // ou revenir. Le joueur 1 va où il veut : trop loin, le joueur 2 est téléporté près de lui.
    float farNow = 0, farShown = 0;  // l'écart entre les deux ; combien on voit du message
    double farAt = 0;
    static inline float kFarthest = 90, kOnFoot = 25;
    float limit = 90;
    float limitWas = 90;
    double carAt = -10, broughtAt = -10, nearAt = 0;
    // `who` s'éloigne dans la direction (x, y) alors qu'il ne lui reste que `room` mètres.
    static void stops(Ped who, float x, float y, float room, Vector3 went) {  // `went` : son avance depuis l'image d'avant
        const Vehicle v = Ride::of(who);
        if (v.valid()) {
            if (!(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == who)) return;
            // Freiné sur les derniers mètres, puis arrêté.
            const float fast = ENTITY::GET_ENTITY_SPEED(v), n = std::sqrt(went.x * went.x + went.y * went.y + went.z * went.z);
            if (n < 0.005f || n > 8) return;
            const Vector3 is{went.x / n * fast, went.y / n * fast, went.z / n * fast};
            const float out = is.x * x + is.y * y, most = std::max(0.0f, room) * 1.6f;
            if (finite(is) && out > most) ENTITY::SET_ENTITY_VELOCITY(v, Vector3{is.x - x * (out - most), is.y - y * (out - most), is.z});
            return;
        }
        if (room >= 0) return;
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(who, TRUE);
        const float back = std::min({-room, went.x * x + went.y * y, 0.35f});  // ce qu'il vient de gagner vers le dehors, pas plus
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(who, Vector3{p.x - x * back, p.y - y * back, p.z}, FALSE, FALSE, FALSE, 0.0f);
    }
    Vector3 wasOne{}, wasTwo{};
    void stays(Ped first, Pad& pad, double now) {
        if (!ped.valid() || ENTITY::IS_ENTITY_DEAD(ped) || ENTITY::IS_ENTITY_DEAD(first)) return;
        const Vector3 a = ENTITY::GET_ENTITY_COORDS(first, TRUE), b = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        if (!finite(a) || !finite(b)) return;
        const float apart = std::hypot(a.x - b.x, a.y - b.y);
#ifdef JOURNAL
        static double told = 0;
        if (now - told > 5) told = now, say("écart %.0f m sur %.0f, J1 %s, J2 %s", apart, limit, Ride::of(first).valid() ? "en voiture" : "à pied", Ride::of(ped).valid() ? "en voiture" : "à pied"),
            say("   caméra : %d images, dont %d sans le mod", images::all.exchange(0), images::missed.exchange(0));
#endif
        const Vector3 one = wasOne, two = wasTwo;
        wasOne = a, wasTwo = b;
        farNow = apart;
        const Vehicle his = Ride::of(first), mine = Ride::of(ped);
        if (his.valid() || mine.valid()) carAt = now;
        // Descendus loin l'un de l'autre : le mur se resserre à mesure qu'ils se rapprochent.
        limit = now - carAt < 5 ? kFarthest : std::clamp(apart + 0.5f, kOnFoot, std::max(kOnFoot, limit));
        // (Juste après un déplacement d'un coup, le jeu rend parfois une place fausse pendant une image ou deux, essai 237.)
        const float tooFar = limit + (limit > 75 ? 10.0f : 15.0f);
        if (apart < tooFar) nearAt = now;
        if (std::hypot(a.x - one.x, a.y - one.y) > 8 || std::hypot(b.x - two.x, b.y - two.y) > 8) return void(limit = limitWas);
        limitWas = limit;
        if (now - nearAt > 0.7 && now - broughtAt > 2 && reaches(first, his, apart)) {
            broughtAt = now, farNow = 0;
            return;
        }
        if (apart < 1 || (his.valid() && his == mine)) return;
        const float x = (b.x - a.x) / apart, y = (b.y - a.y) / apart, room = limit - apart;  // du joueur 1 vers le joueur 2
        // À pied, le stick du joueur 2 ne pousse plus vers le dehors : il glisse le long du mur.
        if (!mine.valid() && !ride.entering() && room < 0.4f) {
            const float c = std::cos(camera.yaw), s = std::sin(camera.yaw);
            float wx = pad.lx * c - pad.ly * s, wy = pad.lx * s + pad.ly * c;
            const float out = wx * x + wy * y;
            if (out > 0) {
                wx -= out * x, wy -= out * y;
                pad.lx = wx * c + wy * s, pad.ly = -wx * s + wy * c;
                pad.pressed &= ~uint32_t(kX);
                if (std::hypot(pad.lx, pad.ly) < 0.3f) pad.lx = pad.ly = 0;
            }
        }
        const float twoOut = (b.x - two.x) * x + (b.y - two.y) * y;
        if (mine.valid() || (twoOut > 0.002f && twoOut < 3)) stops(ped, x, y, room, Vector3{b.x - two.x, b.y - two.y, b.z - two.z});
    }
    // Téléporté près du joueur 1 : à une place libre de son véhicule, sinon à côté (derrière s'il roule). Faux : pas maintenant.
    bool reaches(Ped first, Vehicle his, float apart) {
        int seat = -1;
        if (his.valid()) {
            const int most = std::clamp(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(his), 0, 16);
            for (int i = 0; i < most && seat < 0; i++) if (VEHICLE::IS_VEHICLE_SEAT_FREE(his, i)) seat = i;
        }
        const float high = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(first, FALSE);
        const bool flies = seat < 0 && std::isfinite(high) && high > 4;
        if (flies && apart < 160) return false;  // un saut, une chute : on attend qu'il se pose
        say("le joueur 1 est trop loin (%.0f m) : joueur 2 téléporté, place %d", apart, seat);
        joins(first, false, flies ? high - 1 : 0, his.valid() && ENTITY::GET_ENTITY_SPEED(his) > 3);
        if (seat >= 0) PED::SET_PED_INTO_VEHICLE(ped, his, seat);
        return true;
    }

    // `refill` : les armes du joueur 1 aussi. `down` : combien plus bas que lui. `behind` : derrière son véhicule.
    void joins(Ped first, bool refill = true, float down = 0, bool behind = false) {
        float heading = 0;
        Vector3 spot = beside(first, &heading);
        if (behind) {
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(first, TRUE), ahead = ENTITY::GET_ENTITY_FORWARD_VECTOR(first);
            spot = Vector3{at.x - ahead.x * 7, at.y - ahead.y * 7, at.z + 0.3f};
        }
        spot.z -= down;
        if (!finite(spot)) return;
        ride.frees();
        ride.target = Vehicle{};
        if (Ride::of(ped).valid()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped, FALSE, FALSE);
        else TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
        stance.on = toss.on = false;
        if (refill) g_armoury.asks(ped, first);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped, spot, FALSE, FALSE, FALSE, 0.0f);
        ENTITY::SET_ENTITY_HEADING(ped, heading);
        TASK::TASK_STAND_STILL(ped, -1);
        moving = sprint = false;
        jumpAt = 0;
        jumpTold = true;
        crouched = covered = false;
        camera.behind(spot, heading);
        say("joueur 2 ramené : %.2f %.2f %.2f", spot.x, spot.y, spot.z);
    }

    bool comes(Ped first) {
        const uint32_t who = uint32_t(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(0));
        if (who != kJason && who != kLucia) {
            say("le joueur 1 n'est ni Jason ni Lucia (%08X) : pas de joueur 2", who);
            return false;
        }
        const uint64_t model = who == kLucia ? kModelJason : kModelLucia;
        float heading = 0;
        Vector3 spot = beside(first, &heading);
        spot.z -= 1.0f;  // les pieds au sol (GET_ENTITY_COORDS est à un mètre du sol)
        Ped made{};
        uint32_t outfit = 0;
        const Ped other = PLAYER::VI_GET_SECONDARY_PLAYER_PED();
        if (other.valid() && ENTITY::DOES_ENTITY_EXIST(other)) outfit = outfitSave(other);
        const bool ok = outfit ? spawnPedOutfit(model, spot, heading, outfit, &made) : spawnPed(model, spot, heading, &made);
        if (outfit) outfitRelease(outfit);
        say("joueur 2 : %s, tenue %u, %s", who == kLucia ? "Jason" : "Lucia", outfit, ok ? "créé" : "refusé");
        if (!made.valid()) return false;
        *this = Player2{};
        ped = made;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped, TRUE, TRUE);
        ENTITY::SET_ENTITY_VISIBLE(ped, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, TRUE);
        PED::SET_PED_KEEP_TASK(ped, TRUE);
        PED::SET_PED_CAN_PLAY_AMBIENT_ANIMS(ped, FALSE);
        const Hash side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(first);
        if (side) PED::SET_PED_RELATIONSHIP_GROUP_HASH(ped, side);
        TASK::TASK_STAND_STILL(ped, -1);
        const float angle = CAM::GET_GAMEPLAY_CAM_FOV();
        camera.degrees = std::isfinite(angle) ? std::clamp(angle, 40.0f, 65.0f) : 50.0f;
        camera.behind(ENTITY::GET_ENTITY_COORDS(ped, TRUE), heading);
        g_armoury.asks(ped, first);
        say("joueur 2 : cap %.2f, cap lu %.2f, angle de caméra %.1f", heading, ENTITY::GET_ENTITY_HEADING(ped), camera.degrees);
        return true;
    }

    bool inAir() const {
        return ENTITY::IS_ENTITY_IN_AIR(ped) || PED::IS_PED_CLIMBING(ped) || PED::IS_PED_FALLING(ped) || PED::IS_PED_JUMPING(ped) || PED::IS_PED_VAULTING(ped);
    }

    void rests() {
        if (crouched) TASK::TASK_DUCK(ped, 600000);
        else TASK::TASK_STAND_STILL(ped, -1);
    }
    // À couvert : RB, X ou le stick poussé un moment l'en sort.
    bool hides(const Pad& pad, double now) {
        if (!covered) return false;
        if (std::hypot(pad.lx, pad.ly) < 0.7f) coveredAt = std::max(coveredAt, now - 0.8);
        if (!(pad.pressed & (kRB | kX)) && now - coveredAt < 1.2) return true;
        covered = false;
        TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
        return false;
    }

    void moves(const Pad& pad, Vector3 at, float dt, double now) {
        const float push = std::min(1.0f, std::hypot(pad.lx, pad.ly));
        if (push < 0.3f) sprint = false;
        if (pad.pressed & kA) sprint = true, crouched = false;
        if (pad.pressed & kL3) {
            crouched = !crouched;
            if (crouched) sprint = false;
            if (!moving) rests();
            say("joueur 2 %s", crouched ? "s'accroupit" : "se relève");
        }
        if ((pad.pressed & kX) && now - jumpAt > 0.7) feel.asks(Feel::kJump, ped, at, push > 0.3f ? 1.6f : 1.0f, now);
        if (pad.pressed & kRB) feel.asks(Feel::kCover, ped, at, 2.5f, now);
        bool hit = false;
        Vector3 wall{};
        const Feel::What asked = feel.answers(&hit, &wall, now);
        if (asked == Feel::kJump) {
            jumpAt = now;
            jumpZ = jumpTop = at.z;
            jumpTold = false;
            moving = crouched = false;
            climbs = hit, pushed = false;
            if (hit) TASK::TASK_CLIMB(ped, FALSE);
            else TASK::TASK_JUMP(ped, FALSE);
            say("joueur 2 %s", hit ? "escalade" : "saute");
        } else if (asked == Feel::kCover) {
            say("couverture : %s", hit ? "un mur" : "rien devant");
            if (hit) {
                covered = true, coveredAt = now;
                moving = crouched = sprint = false;
                TASK::TASK_PUT_PED_DIRECTLY_INTO_COVER(ped, wall, -1, FALSE, 0.5f, FALSE, FALSE, 0, FALSE, FALSE, FALSE);
                return;
            }
        }
        if (jumpAt) {
            const double since = now - jumpAt;
            jumpTop = std::max(jumpTop, at.z);
            const bool up = inAir();
            const bool still = since < 0.7 || (since < 2.5 && up);
            if (climbs && since > 0.4 && !up) {  // trop haut pour grimper : un saut
                climbs = false;
                TASK::TASK_JUMP(ped, FALSE);
            }
            // Le saut donné par un ordre ne monte que de 30 cm : un élan au départ du sol le met à la hauteur de celui du joueur 1.
            // Donné avant que ses pieds quittent le sol, l'élan se perd : il attend le départ, et dure jusqu'à ce qu'il monte vraiment.
            const float rise = at.z - jumpZ;
            if (!climbs && !pushed && (ENTITY::IS_ENTITY_IN_AIR(ped) || rise > 0.05f || since > 0.3)) pushed = true, pushedAt = now;
            const double lift = now - pushedAt;
            if (pushed && (lift < 0.12 || (lift < 0.3 && rise < 0.25f && jumpTop - jumpZ < 0.3f))) {
                const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(ped);
                const float go = std::clamp(ENTITY::GET_ENTITY_SPEED(ped), 0.0f, 7.0f);
                ENTITY::SET_ENTITY_VELOCITY(ped, Vector3{f.x * go, f.y * go, 3.9f});
            }
            if (!jumpTold && (since > 1.5 || !still)) {
                jumpTold = true;
                say("saut : %.2f m de haut, %.2f s", jumpTop - jumpZ, since);
            }
            if (still) return;
            if (since > 2.0) jumpAt = 0;
        }
        if (push < 0.12f) {
            if (moving) {
                moving = false;
                TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(ped, 0);
                rests();
            }
            return;
        }
        // Le stick, vu de la caméra du joueur 2.
        const float heading = wrap(camera.yaw + std::atan2(-pad.lx, pad.ly));
        const float dx = -std::sin(heading), dy = std::cos(heading);
        const float wanted = sprint || (pad.buttons & kA) ? 3.0f : crouched ? 0.4f + push * 0.5f : 0.4f + push * 1.6f;
        pace = moving ? pace + (wanted - pace) * towards(wanted > pace ? 12.0f : 16.0f, dt) : wanted;
        if (moving && distance(at, stuckAt) < 0.25f) {
            if (now - stuckSince > 1.2) {  // il pousse sans avancer : la marche repart de zéro
                TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
                moving = false;
                stuckSince = now;
            }
        } else {
            stuckAt = at;
            stuckSince = now;
        }
        const float turn = std::fabs(wrap(heading - taskHeading));
        const double since = now - taskAt;
        if (!moving || turn > 0.32f || since >= 0.45 || (since >= 0.09 && (turn > 0.13f || std::fabs(wanted - taskPace) > 0.2f))) {
            const float lead = 4.5f + std::max(0.0f, wanted - 1.0f) * 3.0f;
            TASK::TASK_GO_TO_COORD_ANY_MEANS(ped, Vector3{at.x + dx * lead, at.y + dy * lead, at.z}, wanted, Entity{}, FALSE, 0, 0.0f);
            taskHeading = heading;
            taskPace = wanted;
            taskAt = now;
        }
        PED::SET_PED_DESIRED_HEADING(ped, heading);
        TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(ped, pace);
        moving = true;
    }

    // En commençant à viser, l'image va sur la personne la plus proche du milieu.
    void snaps(Ped first) {
        float best = 0.21f;  // douze degrés
        locked = Entity{};
        for (Entity e : world(VH_WORLD_PEDS)) {
            if (e == ped || e == first || !alive(e)) continue;
            Vector3 p = ENTITY::GET_ENTITY_COORDS(e, TRUE);
            p.z += 0.35f;
            const float d = distance(p, camera.from);
            if (d < 2 || d > 45) continue;
            const Vector3 u{(p.x - camera.from.x) / d, (p.y - camera.from.y) / d, (p.z - camera.from.z) / d};
            const float off = std::acos(std::clamp(u.x * camera.ahead.x + u.y * camera.ahead.y + u.z * camera.ahead.z, -1.0f, 1.0f));
            if (off < best && ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(ped, e, TRUE, FALSE)) best = off, locked = e;
        }
    }
    // La visée glisse vers la personne choisie et la suit. Un coup de stick droit la lâche.
    void tracks(const Pad& pad, float dt) {
        if (!locked.valid()) return;
        if (pad.lt < 0.3f || std::hypot(pad.rx, pad.ry) > 0.45f || !alive(locked)) return void(locked = Entity{});
        Vector3 p = ENTITY::GET_ENTITY_COORDS(locked, TRUE);
        p.z += 0.35f;
        const float d = distance(p, camera.from);
        if (d < 1.2f || d > 60) return void(locked = Entity{});
        const float k = towards(16, dt);
        camera.yaw = wrap(camera.yaw + wrap(std::atan2(-(p.x - camera.from.x), p.y - camera.from.y) - camera.yaw) * k);
        camera.pitch += (std::clamp(-std::asin(std::clamp((p.z - camera.from.z) / d, -1.0f, 1.0f)), -0.75f, 1.2f) - camera.pitch) * k;
    }
    // Une balle est partie : recul de l'image, et la vie de celui qui est visé pour savoir si elle a touché.
    void shot(double now) {
        camera.kick = std::min(0.10f, camera.kick + arms.recoil);
        camera.pitch = std::max(-0.75f, camera.pitch - arms.recoil * (locked.valid() ? 0.0f : 0.25f));
        camera.yaw = wrap(camera.yaw + arms.recoil * 0.25f * (float(std::rand() % 2001) / 1000.0f - 1.0f));
        const Entity who = camera.person ? camera.what : locked;
        if (who.valid() && !(who == target && now < watchUntil)) target = who, targetHealth = ENTITY::GET_ENTITY_HEALTH(who);
        if (who.valid()) watchUntil = now + 0.6;
        shots++;
        // Le tir du jeu fait le geste, la flamme et le bruit, mais sa balle ne touche pas toujours : à vérifier un instant après.
        if (who.valid() && arms.sent.weapon) owed = {who, ENTITY::GET_ENTITY_HEALTH(who), arms.sent.weapon, arms.sent.pellets, arms.sent.spread, now, camera.end};
    }
    void watches(double now) {
        if (owed.weapon && now - owed.at > 0.07) {
            const Owed o = owed;
            owed.weapon = 0;
            if (alive(o.who) && ENTITY::GET_ENTITY_HEALTH(o.who) == o.health) {
                Vector3 to = o.aim;
                const Vector3 body = ENTITY::GET_ENTITY_COORDS(o.who, TRUE);
                if (distance(to, body) > 1.3f) to = Vector3{body.x, body.y, body.z + 0.3f};
                const bool gone = arms.bullet(ped, to, o.weapon, 0, o.pellets, o.spread);
                if (shots < 20) say("   la balle du jeu n'a pas touché, tirée vers la personne : %s", gone ? "oui" : "non");
            } else if (shots < 20) say("   la balle du jeu a touché elle-même");
        }
        if (!target.valid() || now > watchUntil) return;
        if (!ENTITY::DOES_ENTITY_EXIST(target)) return void(target = Entity{});
        const int is = ENTITY::GET_ENTITY_HEALTH(target);
        if (is < targetHealth) {
            killed = ENTITY::IS_ENTITY_DEAD(target);
            markedAt = now, hits++;
            say("   touché : vie %d -> %d%s", targetHealth, is, killed ? ", mort" : "");
            targetHealth = is;
            if (killed) target = Entity{};
        }
    }
    Entity locked{}, target{};
    struct Owed { Entity who; int health; uint32_t weapon; int pellets; float spread; double at; Vector3 aim; } owed{};
    int targetHealth = 0, shots = 0, hits = 0;
    double watchUntil = 0, markedAt = -10;
    bool killed = false;
    // À mains nues ou avec une arme blanche : la personne juste devant.
    void strikes(Vector3 at, Ped first, double now) {
        if (now < fightUntil) return;
        float best = 3.0f;
        Ped who{};
        for (Entity e : world(VH_WORLD_PEDS)) {
            if (e == ped || e == first || !alive(e)) continue;
            const Vector3 p = ENTITY::GET_ENTITY_COORDS(e, TRUE);
            const float d = distance(p, at);
            if (d < best && (p.x - at.x) * camera.ahead.x + (p.y - at.y) * camera.ahead.y > 0) best = d, who = e;
        }
        if (!who.valid()) return;
        TASK::TASK_COMBAT_PED(ped, who, 0, 0, 0, 0);
        fightUntil = now + 1.4;
        moving = false;
    }
    void heals(double now) {
        const float most = float(std::max(1, ENTITY::GET_ENTITY_MAX_HEALTH(ped, FALSE))), is = float(ENTITY::GET_ENTITY_HEALTH(ped)) / most;
        if (is < health - 0.004f) hurtAt = now;
        health = is;
        // Comme pour le joueur 1 : la moitié revient toute seule, au calme.
        if (is > 0 && is < 0.5f && now - hurtAt > 7 && now - healAt > 0.5) {
            healAt = now;
            ENTITY::SET_ENTITY_HEALTH(ped, int(std::min(0.5f, is + 0.02f) * most + 0.5f), Entity{}, FALSE, FALSE);
        }
    }

    // Mort : il reste à terre, sa caméra aussi. Le joueur 1 le relève en restant trois secondes près de lui ; Start le fait revenir à côté.
    // Faux quand il n'y a plus rien à faire ici.
    bool lies(const Pad& pad, Ped first, float dt, double now) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        if (!finite(at)) return false;
        if (!downAt) {
            downAt = now, helpedAt = 0;
            ride.frees();
            ride.target = Vehicle{};
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped, TRUE, TRUE);  // le jeu ne l'enlève pas
            moving = stance.on = crouched = covered = sprint = false;
            jumpAt = 0;
            wheel = Wheel{};
            say("joueur 2 à terre");
        }
        const Vector3 his = ENTITY::GET_ENTITY_COORDS(first, TRUE);
        const bool close = distance(at, his) < 2.2f && !PED::IS_PED_IN_ANY_VEHICLE(first, FALSE, FALSE, FALSE) && !ENTITY::IS_ENTITY_DEAD(first);
        if (!close) helpedAt = 0;
        else if (!helpedAt) helpedAt = now;
        camera.follows(ped, at, pad, dt, Shoulder::kOnFoot, 0);
        const float done = helpedAt ? std::clamp(float((now - helpedAt) / 3), 0.0f, 1.0f) : 0.0f;
        drawText(close ? T("Le joueur 1 te relève", "Player 1 is helping you up") : T("À terre", "Down"), 0.5f, 0.70f, 0.034f, 0xFFFFFFFF, 1);
        if (close) {
            drawRect(0.42f, 0.755f, 0.16f, 0.008f, 0x0E1018C8);
            drawRect(0.42f, 0.755f, 0.16f * done, 0.008f, 0x8FE3A4FF);
        } else drawText(T("Le joueur 1 peut te relever en venant près de toi   ·   Start : revenir à côté de lui", "Player 1 can help you up by coming close   ·   Start: come back next to them"), 0.5f, 0.755f, 0.020f, 0xD8DCE6FF, 1);
        if (done < 1) return true;
        PED::RESURRECT_PED(ped);
        PED::REVIVE_INJURED_PED(ped);
        const int most = std::max(1, ENTITY::GET_ENTITY_MAX_HEALTH(ped, FALSE));
        ENTITY::SET_ENTITY_HEALTH(ped, most * 6 / 10, Entity{}, FALSE, FALSE);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped, FALSE, FALSE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, TRUE);
        TASK::TASK_STAND_STILL(ped, -1);
        const bool up = !ENTITY::IS_ENTITY_DEAD(ped);
        say("joueur 2 relevé : %s, vie %d sur %d", up ? "oui" : "non", ENTITY::GET_ENTITY_HEALTH(ped), most);
        downAt = helpedAt = 0;
        health = 0.6f;
        if (up) g_armoury.asks(ped, first);
        return up;
    }

    void step(Pad pad, Ped first, float dt, double now) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        if (!finite(at)) return;
        heals(now);
        arms.reads(ped, now);
        g_armoury.follows(ped, first, now);
        const bool held = pad.buttons & kLB;
        if ((pad.buttons & kDown) && !held) {  // changer de vue : le X ne le fait pas sauter
            if (pad.pressed & kX) {
                int& view = Shoulder::view[Ride::of(ped).valid()];
                view = (view + 1) % 3;
                say("vue du joueur 2 : %d", view + 1);
            }
            pad.pressed &= ~uint32_t(kX), pad.buttons &= ~uint32_t(kX);
        }
        const int chosen = wheel.picks(arms.list, arms.at, held, pad, now);
        arms.ground = &ground;
        if (chosen >= 0) arms.takes(ped, chosen);
        if (wheel.let >= 0 && !Ride::of(ped).valid() && !ride.entering()) arms.lets(ped, wheel.let, now);
        if (wheel.open) pad.rx = pad.ry = 0, pad.buttons &= ~uint32_t(kB), pad.pressed &= ~uint32_t(kB);
        if (const uint32_t fresh = g_armoury.pickedNew) {  // ramassée : dans sa roue tout de suite, et en main
            g_armoury.pickedNew = 0;
            arms.readAt = 0, arms.reads(ped, now);
            for (int i = 0; i < int(arms.list.size()); i++)
                if (arms.list[size_t(i)].hash == fresh) { arms.takes(ped, i); break; }
        }
        arms.swaps(ped, now);
        ground.looks(ped, at, !Ride::of(ped).valid() && !ride.entering(), now);
        if ((pad.pressed & kRight) && !wheel.open && !Ride::of(ped).valid()) bombs.presses(now);
        bombs.looks(ped, now);

        const Vehicle in = ride.entering() ? Vehicle{} : Ride::of(ped);
        const bool driver = in.valid() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(in, -1) == ped;
        bool aims = false;
        float heading = 0;
        Vector3 seen = at;
        if (ride.climbs(ped, pad, now)) {
            moving = false;
        } else if (in.valid()) {
            moving = false;
            jumpAt = 0;
            seen = ENTITY::GET_ENTITY_COORDS(in, TRUE);
            heading = ENTITY::GET_ENTITY_HEADING(in);
            // La vitesse le long du capot, négative en marche arrière.
            const Vector3 nose = ENTITY::GET_ENTITY_FORWARD_VECTOR(in);
            ride.measures(ped, in, seen, nose, now);
            const bool leaving = now - ride.leftAt < 2.5;
            if ((pad.pressed & kY) && !leaving) ride.leaves(ped, in, now);
            else if (!leaving) {
                if (driver) ride.drives(ped, in, pad, dt, now);
                // Au volant RB tire où l'on regarde ; passager, comme à pied.
                aims = driver ? (pad.buttons & kRB) != 0 : pad.lt > 0.3f || pad.rt > 0.3f;
                if (aims && !stance.on) {
                    if (!arms.gun() || arms.list[size_t(arms.at)].kind == 3) arms.takesKind(ped, {2, 3});
                    snaps(first);
                }
                if (aims && arms.gun()) {
                    camera.sees(in);
                    if (!driver && (!stance.on || distance(stance.aim, camera.end) > std::max(1.5f, distance(at, camera.end) * 0.12f) || now - stance.at > 6)) {
                        TASK::TASK_VEHICLE_AIM_AT_COORD(ped, camera.end);
                        stance.aim = camera.end, stance.at = now;
                    }
                    stance.on = true;
                    tracks(pad, dt);
                    if ((driver || pad.rt > 0.5f) && arms.fires(ped, camera.end, now, false)) shot(now);
                } else if (stance.on) {
                    stance.on = false;
                    if (!driver) TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
                }
            }
        } else {
            if (ride.mine.valid()) ride.frees();
            ride.looks(ped, at, first, now);
            const bool free = !inAir() && !jumpAt;
            if (free && !fightUntil && !ride.entering() && !toss.on) arms.keeps(ped, now);
            if (arms.list[size_t(arms.at)].kind == 4) arms.bombs = &bombs, toss.ready();
            else if (toss.on) toss.ends(ped);
            aims = arms.list[size_t(arms.at)].kind >= 2 && free && !wheel.open && !arms.swapping() && (pad.lt > 0.3f || pad.rt > 0.3f);
            if (toss.on) {  // il finit son geste, même si la gâchette est relâchée
                aims = true, covered = moving = sprint = false;
                camera.sees(ped), arms.onto = camera.what;
                if (toss.leaves(ped, dt, now) && arms.fires(ped, camera.end, now, true)) shot(now);
                if (!toss.on) stance.on = true, stance.at = 0;  // puis il se remet à viser, ou se repose
            } else if ((pad.pressed & kY) && free && ride.nearby.valid()) {
                moving = stance.on = crouched = covered = false;
                ride.enters(ped, first, now);
            } else if (aims) {
                covered = false;
                if (!stance.on && pad.lt > 0.3f) snaps(first);
                camera.sees(ped);
                moving = sprint = false;
                stance.holds(ped, at, camera.end, camera.yaw, pad, now);
                arms.bombs = &bombs, arms.onto = camera.what;
                tracks(pad, dt);
                if (pad.rt > 0.5f && now - stance.first > 0.30) {
                    if (arms.list[size_t(arms.at)].kind == 4 && toss.ready()) {
                        if (arms.canThrow(now)) toss.begins(ped, at, camera.end, now);
                    } else if (arms.fires(ped, camera.end, now, true)) shot(now);
                }
                if (pad.pressed & kB) arms.reloads(ped, now);
            } else {
                if (stance.on) {
                    stance.on = false;
                    rests();
                }
                if (pad.pressed & kB) arms.reloads(ped, now);
                if ((pad.rt > 0.5f || (pad.pressed & kB)) && arms.list[size_t(arms.at)].kind < 2 && free) covered = false, strikes(at, first, now);
                if (fightUntil && now >= fightUntil) {  // le coup est donné : il ne se bat pas tout seul
                    fightUntil = 0;
                    TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
                    TASK::TASK_STAND_STILL(ped, -1);
                }
                if (!fightUntil && !hides(pad, now)) moves(pad, at, dt, now);
            }
        }
        arms.settles(ped, camera.end, dt, now);
        watches(now);
        if (!aims) locked = Entity{}, camera.person = false;
        camera.follows(ped, seen, pad, dt, in.valid() ? Shoulder::kRides : aims ? Shoulder::kAims : Shoulder::kOnFoot, heading, in, ride.big);

        HudState h{};
        h.health = std::clamp(health, 0.0f, 1.0f);
        h.aiming = aims, h.touched = camera.person || locked.valid(), h.spread = arms.bloom, h.mark = float(now - markedAt), h.killed = killed, h.reloading = now < arms.reloadUntil;
        h.inCar = in.valid(), h.driver = driver, h.speed = std::fabs(ride.speed);
        h.at = at, h.yaw = camera.yaw, h.turned = wrap((in.valid() ? heading : ENTITY::GET_ENTITY_HEADING(ped)) - camera.yaw);
        h.firstThere = true, h.firstAt = ENTITY::GET_ENTITY_COORDS(first, TRUE);
        h.stars = PLAYER::GET_PLAYER_WANTED_LEVEL(first);
        h.weapon = arms.at, h.weapons = &arms.list;
        // La vraie mini-carte est posée par Tequila quand le jeu la montre ; sinon la nôtre : flèche du bas, ou en conduisant.
        if (pad.pressed & kDown) mapUntil = now + 10;
        const int shown = mapShown ? mapShown() : 0;
        h.map = shown > 0, h.mapLight = float(shown) / 255;
        h.radar = !h.map && (now < mapUntil || in.valid());
        if (!stopped || !stopped()) {  // rien par-dessus le menu pause
            hud.draws(h, now);
            // Près de la limite, à la place des sous-titres ; il apparaît et s'efface doucement, sans clignoter.
            const float step = std::clamp(float(now - farAt), 0.0f, 0.1f) * 2;
            farAt = now;
            farShown = std::clamp(farShown + (farNow > limit * (farShown > 0 ? 0.68f : 0.74f) ? step : -step), 0.0f, 1.0f);
            if (farShown > 0.02f)
                hud::text(T("Zone limitée : reste près du joueur 1", "Limited area: stay close to player 1"), hud::kW / 2, hud::kH * 0.865f, 30, 0xFFFFFF00u | uint32_t(farShown * 225), 1);
            ground.draws(now);
            if (wheel.open) wheel.draws(arms.list, now);
        }

        if (now - notedAt > 0.5) {
            notedAt = now;
            say("j2 %.2f %.2f %.2f  vitesse %.2f  stick %.2f %.2f  allure %.2f  cap voulu %.2f lu %.2f  caméra %.2f recul %.2f", at.x, at.y, at.z,
                ENTITY::GET_ENTITY_SPEED(ped), pad.lx, pad.ly, moving ? pace : 0.0f, taskHeading, ENTITY::GET_ENTITY_HEADING(ped), camera.yaw, camera.radius);
            const HudWeapon& w = arms.list[size_t(arms.at)];
            say("   vie %.2f  arme %s %d/%d  %s%s%s  élan %.1f  volant %.2f  action %d", health, w.name, w.rounds, w.spare, aims ? "vise " : "",
                in.valid() ? driver ? "conduit" : "passager" : "à pied", ride.entering() ? " monte" : covered ? " à couvert" : PED::IS_PED_DUCKING(ped) ? " accroupi" : crouched ? " accroupi ?" : "", ride.speed, ride.steer, ride.action);
        }
    }
};

Player2 g_two;

// ---- Le menu (touche !) -------------------------------------------------------------------------------------------------------------------

struct Choice {
    const char* name;  // comme Tequila l'appelle
    const char* label;
    const char* english;
    const char* values[6];
    int count, at;
};
Choice g_choices[] = {
    {"crowd_density", "Passants", "Pedestrians", {"0%", "10%", "25%", "40%", "65%", "100%"}, 6, 2},
    {"traffic_density", "Voitures", "Traffic", {"0%", "10%", "25%", "40%", "65%", "100%"}, 6, 2},
    {"draw_scale", "Détails au loin", "Far detail", {"50%", "70%", "100%"}, 3, 0},
};

struct Menu {
    // « ! » sur un clavier français (² ouvre la console de ViceHook, Tequila se sert d'Alt Gr) ; ailleurs, la touche au même endroit : « / » en QWERTY.
    static DWORD key() {
        static const DWORD is = [] {
            const HKL his = GetKeyboardLayout(0);
            const DWORD at = PRIMARYLANGID(LOWORD(reinterpret_cast<uintptr_t>(his))) == LANG_FRENCH ? 0 : MapVirtualKeyExW(0x35, MAPVK_VSC_TO_VK, his);
            return at ? at : DWORD(VK_OEM_8);
        }();
        return is;
    }
    enum { kJoin, kBring, kChoices, kRows = kChoices + 3 };
    enum : uint32_t { kPink = 0xFF5FA2FF, kWhite = 0xFFFFFFFF, kGrey = 0xB9BCC8FF };
    bool open = false;
    int row = 0, owner = 0;
    DWORD keys[16]{};
    int waiting = 0;
    char told[160]{};
    double toldUntil = 0;
    wchar_t file[MAX_PATH]{};

    void tells(const char* what, double now) {
        std::snprintf(told, sizeof(told), "%s", what);
        toldUntil = now + 5;
    }
    void shows(bool on) {
        if (on == open) return;
        open = on;
        waiting = 0;
        if (on) owner = inputOwnerPush(g_module, "Écran partagé", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
        else if (owner) inputOwnerPop(owner), owner = 0;
        if (menuOpen) menuOpen(on);
        say("menu %s", on ? "ouvert" : "fermé");
    }
    bool sets(const Choice& c) {
        const bool ok = setting && setting(c.name, c.values[c.at]);
        say("réglage %s = %s : %s", c.name, c.values[c.at], ok ? "pris" : "refusé");
        return ok;
    }
    // Les choix gardés à côté du mod, puis donnés à Tequila.
    void begins() {
        GetModuleFileNameW(g_module, file, MAX_PATH);
        if (wchar_t* dot = std::wcsrchr(file, L'.')) wcscpy_s(dot, size_t(file + MAX_PATH - dot), L".ini");
        for (Choice& c : g_choices) {
            wchar_t key[32], got[16];
            MultiByteToWideChar(CP_UTF8, 0, c.name, -1, key, 32);
            GetPrivateProfileStringW(L"menu", key, L"", got, 16, file);
            char text[16]{};
            WideCharToMultiByte(CP_UTF8, 0, got, -1, text, sizeof(text), nullptr, nullptr);
            for (int i = 0; i < c.count; i++)
                if (!std::strcmp(text, c.values[i])) c.at = i;
            sets(c);
        }
    }
    void changes(Choice& c, int by, double now) {
        const int was = c.at;
        c.at = std::clamp(c.at + by, 0, c.count - 1);
        if (c.at == was) return;
        if (!sets(c)) {
            c.at = was;
            tells(T("Réglage impossible ici : il est fixé au lancement.", "Not possible here: it was set at launch."), now);
            return;
        }
        wchar_t key[32], value[16];
        MultiByteToWideChar(CP_UTF8, 0, c.name, -1, key, 32);
        MultiByteToWideChar(CP_UTF8, 0, c.values[c.at], -1, value, 16);
        WritePrivateProfileStringW(L"menu", key, value, file);
        if (&c != &g_choices[2]) tells(T("Ceux qui sont déjà là partent ou arrivent petit à petit.", "Those already there leave or arrive little by little."), now);
    }

    void draws(const Pad& pad, bool split, double now) const {
        constexpr float x = 0.025f, y = 0.05f, w = 0.27f, line = 0.036f, size = 0.021f;
        const float h = 0.062f + line * kRows + 0.066f;
        drawRect(x, y, w, h, 0x0E1018E6);
        drawRect(x, y, w, 0.004f, kPink);
        drawText(T("Écran partagé", "Split screen"), x + 0.012f, y + 0.016f, 0.028f, kWhite, 0);
        float at = y + 0.058f;
        for (int i = 0; i < kRows; i++, at += line) {
            const bool on = i == row, usable = split && (i != kBring || g_two.ped.valid());
            if (on) drawRect(x + 0.006f, at, w - 0.012f, line - 0.003f, 0xFF5FA238);
            const uint32_t ink = !usable ? 0x7A7D89FF : on ? kWhite : kGrey;
            const char* label = i == kJoin ? (g_two.ped.valid() ? T("Faire partir le joueur 2", "Send player 2 away") : T("Faire venir le joueur 2", "Bring player 2 in"))
                              : i == kBring ? T("Ramener le joueur 2 près de moi", "Bring player 2 back to me") : T(g_choices[i - kChoices].label, g_choices[i - kChoices].english);
            drawText(label, x + 0.012f, at + 0.006f, size, ink, 0);
            if (i < kChoices) continue;
            const Choice& c = g_choices[i - kChoices];
            char text[32];
            std::snprintf(text, sizeof(text), "%s %s %s", c.at ? "<" : " ", c.values[c.at], c.at < c.count - 1 ? ">" : " ");
            drawText(text, x + w - 0.012f, at + 0.006f, size, ink, 2);
        }
        const char* state = !split ? T("Écran partagé non demandé à ce lancement", "Split screen was not asked for at launch")
                          : pad.there ? T("Manette 2 : branchée", "Controller 2: connected") : T("Manette 2 : absente (le joueur 2 ne bougera pas)", "Controller 2: missing (player 2 will not move)");
        drawText(now < toldUntil ? told : state, x + 0.012f, at + 0.008f, 0.017f, now < toldUntil ? kPink : pad.there ? 0x8FE3A4FF : 0xFFC46BFF, 0);
        char keysText[120];
        const char sign[2]{key() == VK_OEM_8 ? '!' : char(MapVirtualKeyW(key(), MAPVK_VK_TO_CHAR) & 0x7F), 0};
        std::snprintf(keysText, sizeof(keysText), T("Flèches : choisir   Entrée / A : valider   %s / B : fermer", "Arrows: choose   Enter / A: confirm   %s / B: close"), sign);
        drawText(keysText, x + 0.012f, at + 0.034f, 0.015f, 0x8D909CFF, 0);
    }

    enum What { kNothing, kDoJoin, kDoBring };
    What reads(bool split, double now) {
        What what = kNothing;
        for (int i = 0; i < waiting; i++) {
            const DWORD key = keys[i];
            if (key == Menu::key()) {
                shows(!open);
                break;
            }
            if (!open) continue;
            if (key == VK_ESCAPE || key == VK_BACK || key == VK_GAMEPAD_B) {
                shows(false);
                break;
            }
            const bool left = key == VK_LEFT || key == VK_GAMEPAD_DPAD_LEFT, right = key == VK_RIGHT || key == VK_GAMEPAD_DPAD_RIGHT;
            const bool enter = key == VK_RETURN || key == VK_GAMEPAD_A;
            if (key == VK_UP || key == VK_GAMEPAD_DPAD_UP) row = (row + kRows - 1) % kRows;
            else if (key == VK_DOWN || key == VK_GAMEPAD_DPAD_DOWN) row = (row + 1) % kRows;
            else if (!split) continue;
            else if (row >= kChoices && (left || right)) changes(g_choices[row - kChoices], right ? 1 : -1, now);
            else if (enter && row == kJoin) what = kDoJoin;
            else if (enter && row == kBring && g_two.ped.valid()) what = kDoBring;
        }
        waiting = 0;
        return what;
    }
};
Menu g_menu;

// Sur le fil des scripts, comme le reste.
void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL up) {
    if (!up && g_menu.waiting < 16 && (key == Menu::key() || g_menu.open)) g_menu.keys[g_menu.waiting++] = key;
}

#ifdef ESSAI
PadFn realPadOf;
int WINAPI trialPad(Pad*);
#endif
void main2() {
    char path[MAX_PATH]{};
    if (GetEnvironmentVariableA("ECRAN_PARTAGE_LOG", path, sizeof(path))) g_log = std::fopen(path, "w");
#ifdef JOURNAL  // la version que xolde essaie : un journal à côté du mod (jamais livré)
    if (!g_log && GetModuleFileNameA(g_module, path, sizeof(path) - 20))
        if (char* end = std::strrchr(path, '\\')) std::strcpy(end + 1, "EcranPartage-journal.txt"), g_log = std::fopen(path, "w");
#endif
    while (!padOf) {
        HMODULE tequila = GetModuleHandleW(L"tequila_native.dll");
        if (!tequila) tequila = GetModuleHandleW(L"hustler_game.dll");  // Vodka Continued
        if (tequila) {
            padOf = PadFn(reinterpret_cast<void*>(GetProcAddress(tequila, "tequila_second_pad_v1")));
            looksFrom = CameraFn(reinterpret_cast<void*>(GetProcAddress(tequila, "tequila_second_camera_v1")));
            setting = SettingFn(reinterpret_cast<void*>(GetProcAddress(tequila, "tequila_setting_v1")));
            menuOpen = MenuFn(reinterpret_cast<void*>(GetProcAddress(tequila, "tequila_menu_open_v1")));
            mapShown = MapFn(reinterpret_cast<void*>(GetProcAddress(tequila, "tequila_radar_shown_v2")));
            stopped = MapFn(reinterpret_cast<void*>(GetProcAddress(tequila, "tequila_stopped_v1")));
        }
        if (!padOf || !looksFrom) {
            say("ce Tequila ne sait pas partager l'écran");
            logLine("EcranPartage: this Tequila or Vodka Continued has no second pad; the mod does nothing");
            for (;;) WAIT(60000);
        }
    }
    say("prêt");
#ifdef ESSAI
    realPadOf = padOf, padOf = trialPad;
#endif
    keyboardHandlerRegister(onKey);
    const int menuKey = int(Menu::key());
    inputClaim(g_module, "Écran partagé", &menuKey, 1, "Menu");
    {
        Pad pad{};
        if (padOf(&pad)) g_menu.begins();
    }
    images::starts();
    Ped first{};
    double last = seconds(), startSince = 0, retryAt = 0;
    bool returns = false;  // `returns` : mort, il a demandé à revenir
    double fellAt = 0, upAt = 0;  // le joueur 1 est mort depuis ; il est de nouveau debout depuis
    for (;; WAIT(0)) {
        const double now = seconds();
        const float dt = std::clamp(float(now - last), 0.001f, 0.1f);
        last = now;
        Pad pad{};
        const bool split = padOf(&pad) != 0;  // sinon une seule vue demandée
        const Menu::What asked = g_menu.reads(split, now);
        if (g_menu.open) {
            if (menuOpen) menuOpen(1);
            g_menu.draws(pad, split, now);
            pad = Pad{pad.there, 0, 0, 0, 0, 0, 0, 0, 0};  // le joueur 2 attend aussi
        }
        if (!split) continue;
        const Ped me = PLAYER::PLAYER_PED_ID();
        const bool playing = me.valid() && ENTITY::DOES_ENTITY_EXIST(me) && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
        if (g_two.ped.valid()) {
            if (!g_two.here()) g_two.leaves("le jeu l'a retiré");
            else if (g_two.going) {
                if (g_two.gone(now, dt)) retryAt = now + 1;
            } else if (!playing || me != first) g_two.goes("le joueur 1 change de personnage", now);
            else if (ENTITY::IS_ENTITY_DEAD(g_two.ped)) {
                const bool again = g_two.downAt && now - g_two.downAt > 2 && ((pad.pressed & kStart) || asked == Menu::kDoBring);
                if (again || asked == Menu::kDoJoin || !g_two.lies(pad, me, dt, now)) {
                    g_two.leaves("mort");
                    retryAt = now + 1;
                    returns = again;
                }
            } else {
                startSince = pad.buttons & kStart ? (startSince ? startSince : now) : 0;
                if (startSince && now - startSince > 2) {
                    g_two.goes("Start tenu deux secondes", now);
                    startSince = 0;
                    retryAt = now + 1;
                    continue;
                }
                if (asked == Menu::kDoJoin) {
                    g_two.goes("demandé dans le menu", now);
                    retryAt = now + 1;
                    continue;
                }
                // Le joueur 1 est mort : le joueur 2 lâche tout. Une fois le joueur 1 reparti loin de là, il revient à côté de lui.
                if (ENTITY::IS_ENTITY_DEAD(me)) {
                    if (!fellAt) fellAt = now, say("le joueur 1 est mort : le joueur 2 attend");
                    upAt = 0;
                    pad = Pad{pad.there, 0, 0, 0, 0, 0, 0, 0, 0};
                } else if (fellAt) {
                    pad = Pad{pad.there, 0, 0, 0, 0, 0, 0, 0, 0};
                    if (!upAt) upAt = now;
                    if (now - upAt > 3) {
                        const float apart = distance(ENTITY::GET_ENTITY_COORDS(me, TRUE), ENTITY::GET_ENTITY_COORDS(g_two.ped, TRUE));
                        fellAt = upAt = 0;
                        say("le joueur 1 est de retour, à %.0f m", apart);
                        if (apart > 60) {
                            g_two.goes("le joueur 1 est reparti loin", now);
                            retryAt = now + 1;
                            returns = true;
                            continue;
                        }
                    }
                }
                if (asked == Menu::kDoBring) g_two.joins(me);
                else g_two.stays(me, pad, now);
                g_two.step(pad, me, dt, now);
                g_firstView.steps(me, !g_menu.open && !fellAt && !CAM::IS_AIM_CAM_ACTIVE(), now);
            }
            continue;
        }
        fellAt = upAt = 0;
        if (returns && playing && now >= retryAt) {
            returns = false;
            first = me;
            if (!g_two.comes(me)) retryAt = now + 2;
            last = seconds();
            continue;
        }
        if (asked == Menu::kDoJoin) {
            if (!playing) g_menu.tells(T("Charge d'abord ta partie, puis réessaie en ville.", "Load your game first, then try again in the city."), now);
            else if (now < retryAt) g_menu.tells(T("Attends un instant, puis réessaie.", "Wait a moment, then try again."), now);
            else if (first = me; g_two.comes(me)) g_menu.shows(false);
            else g_menu.tells(T("Impossible ici : il faut jouer Jason ou Lucia, en ville.", "Not possible here: play as Jason or Lucia, in the city."), now), retryAt = now + 2;
            last = seconds();
            continue;
        }
        if (g_menu.open || !playing || !pad.there || now < retryAt) continue;
        if (pad.pressed & kStart) {
            first = me;
            if (!g_two.comes(me)) retryAt = now + 2;
            last = seconds();
        }
    }
}

#ifdef ESSAI
#include "../outils/essai-1.1.inc"
#endif
void armoury2() {
    for (;; WAIT(0)) g_armoury.works(), g_armoury.gathers(), Bombs::makes();
}

}  // namespace

extern "C" BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) g_module = module, scriptRegister(module, main2), scriptRegisterAdditionalThread(module, armoury2);
#ifdef ESSAI
    if (reason == DLL_PROCESS_ATTACH) scriptRegisterAdditionalThread(module, trial2);
#endif
    if (reason == DLL_PROCESS_DETACH) keyboardHandlerUnregister(onKey), scriptUnregister(module);
    return TRUE;
}
