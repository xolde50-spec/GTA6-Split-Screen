// Ce que le joueur 2 sait faire en plus de marcher : ses armes, la visée, le tir, et les véhicules.
// Inclus par ecranpartage.cpp. Conduite, cadences et visée d'après TwinPort (GPL-3.0-or-later) ; entrée en voiture d'après Friendzone (MIT).

constexpr uint32_t joaat(const char* s) {  // GROUP_*, comme le jeu les nomme (en minuscules)
    uint32_t h = 0;
    for (; *s; s++) {
        h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kFists = 0x5595784Fu, kDuke = 0x63701876u;  // poings ; Duke 1922, le pistolet de service

std::vector<Entity> world(int kind) {
    std::vector<Entity> all(1024);
    const int n = worldGetAll(kind, all.data(), int(all.size()));
    all.resize(size_t(std::clamp(n, 0, int(all.size()))));
    return all;
}
bool alive(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) && !ENTITY::IS_ENTITY_DEAD(e); }

// ---- Les armes ----------------------------------------------------------------------------------------------------------------------------

struct Known {
    uint32_t hash, group;
    const char* name;
    int kind;
};
// Les vraies armes de la table (elle a aussi des calibres et des marques).
const std::vector<Known>& arsenal() {
    static std::vector<Known> all = [] {
        std::vector<Known> out;
        for (const auto& w : kWeaponTable) {
            if (w.hash == kFists || !WEAPON::IS_WEAPON_VALID(w.hash)) continue;
            if (std::any_of(out.begin(), out.end(), [&](const Known& k) { return k.hash == w.hash; })) continue;
            const uint32_t g = WEAPON::GET_WEAPONTYPE_GROUP(w.hash);
            const int kind = g == joaat("GROUP_MELEE") ? 1 : g == joaat("GROUP_PISTOL") || g == joaat("GROUP_REVOLVER") ? 2 : g == joaat("GROUP_THROWN") ? 4
                           : WEAPON::IS_WEAPON_A_GUN(w.hash) || g == joaat("GROUP_LAUNCHER") ? 3 : 0;
            if (kind) out.push_back({w.hash, g, w.name, kind});
            else say("arme %08X laissée : %s, groupe %08X", w.hash, w.name, g);
        }
        say("armes : %zu dans ce jeu", out.size());
        return out;
    }();
    return all;
}

// Donner une arme fait attendre quelques images : c'est un autre fil de script qui le fait, la caméra du joueur 2 n'attend pas.
struct Armoury {
    Ped to{};
    std::vector<uint32_t> wanted;
    bool busy = false;

    void asks(Ped ped, Ped first) {
        std::vector<uint32_t> list;
        for (const Known& k : arsenal())
            if (WEAPON::IS_PED_CARRYING_WEAPON(first, k.hash)) list.push_back(k.hash);
        bool gun = false;
        for (const Known& k : arsenal()) gun |= k.kind == 2 && std::find(list.begin(), list.end(), k.hash) != list.end();
        if (!gun) list.push_back(kDuke);  // toujours de quoi se défendre
        to = ped;
        tries = 0, later = false;
        offered = wanted = list;
        busy = true;
    }
    // Ce que le joueur 1 a ramassé ou acheté depuis. (Une seule fois par arme : ce que le joueur 2 a perdu ne revient pas tout seul.)
    void follows(Ped ped, Ped first, double now) {
        if (busy || now < nextAt || !(ped == to) || !alive(first)) return;
        nextAt = now + 1.5;
        std::vector<uint32_t> fresh;
        for (const Known& k : arsenal())
            if (std::find(offered.begin(), offered.end(), k.hash) == offered.end() && WEAPON::IS_PED_CARRYING_WEAPON(first, k.hash)) fresh.push_back(k.hash);
        if (fresh.empty()) return;
        offered.insert(offered.end(), fresh.begin(), fresh.end());
        tries = 0, later = false;
        wanted = fresh;
        busy = true;
    }
    std::vector<uint32_t> offered;
    double nextAt = 0;
    void works() {
        if (!busy) return;
        const Ped ped = to;
        std::vector<uint32_t> list = wanted, again;
        if (later) WAIT(700);
        for (uint32_t w : list) {
            if (!(ped == to) || !alive(ped)) break;
            const bool got = WEAPON::IS_PED_CARRYING_WEAPON(ped, w) || giveWeapon(ped, w);
            if (!(ped == to) || !alive(ped)) break;
            if (!got) again.push_back(w);
            const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(ped, w);
            const int clip = WEAPON::GET_MAX_AMMO_IN_CLIP(ped, w);
            if (type) WEAPON::SET_PED_AMMO_BY_TYPE(ped, type, std::clamp(clip, 1, 200) * 8, 0);
            say("arme %08X : %s, chargeur de %d", w, got ? "donnée" : "refusée", clip);
        }
        // Refusées juste après s'être relevé : redemandées un peu plus tard.
        if (!(ped == to)) return;
        later = !again.empty() && ++tries < 8 && alive(ped);
        wanted = again;
        busy = later;
    }
    bool later = false;
    int tries = 0;

    // Une arme ramassée par terre : donnée (ou ses balles, s'il l'a déjà), puis enlevée du sol.
    Entity lying{};
    uint32_t picked = 0;      // à donner
    uint32_t pickedDone = 0;  // donnée : à annoncer
    int pickedHow = 0;        // 0 : nouvelle ; 1 : seulement ses balles ; 2 : il l'a déjà, balles au maximum (elle reste par terre)
    uint32_t pickedNew = 0;   // nouvelle : à prendre en main
    uint32_t again = 0;       // à redonner : le jeu a laissé l'objet d'avant dans sa main
    bool picks(Entity thing, uint32_t weapon, Ped ped) {
        if (picked || busy || !(ped == to)) return false;
        lying = thing, picked = weapon;
        return true;
    }
    void gathers() {
        if (const uint32_t w = again) {
            const Ped ped = to;
            if (alive(ped)) say("arme %08X redonnée : %s", w, giveWeapon(ped, w) ? "oui" : "non");
            again = 0;
        }
        if (!picked) return;
        const uint32_t w = picked;
        const Ped ped = to;
        Entity thing = lying;
        if (alive(ped) && ENTITY::DOES_ENTITY_EXIST(thing)) {
            const bool had = WEAPON::IS_PED_CARRYING_WEAPON(ped, w);
            const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(ped, w);
            const int rounds = type ? std::max(0, WEAPON::GET_PED_AMMO_BY_TYPE(ped, type)) : 0;
            if (had) {  // il l'a déjà : ses balles, s'il y a de la place
                if (type) WEAPON::SET_PED_AMMO_BY_TYPE(ped, type, std::min(9999, rounds + std::clamp(WEAPON::GET_MAX_AMMO_IN_CLIP(ped, w), 1, 200) * 2), 0);
                const int now = type ? WEAPON::GET_PED_AMMO_BY_TYPE(ped, type) : 0;
                pickedHow = now > rounds ? 1 : 2, pickedDone = w;
                if (now > rounds && !ENTITY::IS_ENTITY_ATTACHED(thing)) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(thing, TRUE, TRUE), ENTITY::DELETE_ENTITY(Any(&thing));
                say("arme au sol %08X : déjà à lui, balles %d puis %d", w, rounds, now);
                picked = 0;
                return;
            }
            // (L'objet d'abord : le jeu reprend parfois celui du sol pour la main, l'effacer ensuite lui viderait la main, essai 227.)
            if (!ENTITY::IS_ENTITY_ATTACHED(thing)) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(thing, TRUE, TRUE), ENTITY::DELETE_ENTITY(Any(&thing));
            WAIT(150);
            bool got = had;
            for (int i = 0; i < 6 && !got && ped == to && alive(ped); i++) if (!(got = giveWeapon(ped, w) || WEAPON::IS_PED_CARRYING_WEAPON(ped, w))) WAIT(300);
            if (ped == to && alive(ped) && (got || WEAPON::IS_PED_CARRYING_WEAPON(ped, w))) {
                const uint32_t kind = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(ped, w);
                const int clip = std::clamp(WEAPON::GET_MAX_AMMO_IN_CLIP(ped, w), 1, 200);
                if (kind) WEAPON::SET_PED_AMMO_BY_TYPE(ped, kind, std::min(9999, rounds + clip * 2), 0);
                if (std::find(offered.begin(), offered.end(), w) == offered.end()) offered.push_back(w);
                pickedHow = 0, pickedDone = pickedNew = w;
            }
            say("arme au sol %08X : %s, balles %d", w, pickedDone == w ? "ramassée" : "refusée", rounds);
        }
        picked = 0;
    }
};
Armoury g_armoury;

// Le C4 du joueur 2. Le jeu ne lance rien pour un personnage comme lui (essai 236) : le mod crée l'objet, le mène de sa main au viseur, et l'y colle.
// La flèche de droite les fait tous sauter.
constexpr uint32_t kSticky = 0x25EAE03Cu;
struct Bombs {
    struct One { Entity thing, on; Vector3 from, to, by; double at, time; bool stuck, falls; };
    std::vector<One> his;
    double until = 0, nextAt = 0;
    int count = 0;

    // À créer : sur le fil de l'armurerie, parce que le jeu met quelques images à donner l'objet.
    static inline uint64_t model = 0;
    static inline One asked{};
    static inline std::atomic<int> state{0};  // 1 : demandé ; 2 : créé ; 3 : refusé
    static void makes() {
        if (state != 1) return;
        Object made{};
        const bool ok = spawnObject(model, asked.from, &made) && made.valid();
        asked.thing = made;
        state = ok ? 2 : 3;
    }
    bool ready() const { return state == 0 && his.size() < 12; }
    // `what` : ce que touche le viseur (une voiture, quelqu'un), ou rien.
    bool throws(Ped ped, Vector3 end, Entity what) {
        const Entity held = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped, 0);
        if (held.valid() && ENTITY::DOES_ENTITY_EXIST(held)) model = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, held);
        if (!model || !ready()) return false;
        Vector3 from = PED::GET_PED_BONE_COORDS(ped, 22798, Vector3{});
        if (!finite(from)) from = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        float d = distance(from, end);
        bool falls = false;
        if (d > 30) {  // trop loin : il retombe à trente mètres
            end = Vector3{from.x + (end.x - from.x) / d * 30, from.y + (end.y - from.y) / d * 30, from.z + (end.z - from.z) / d * 30};
            what = Entity{}, d = 30, falls = true;
        }
        // Le rayon ne dit pas toujours quelle voiture il touche (essai 241) : celle dont la carrosserie est sous le viseur.
        if (!falls && !(what.valid() && ENTITY::DOES_ENTITY_EXIST(what) && (ENTITY::IS_ENTITY_A_VEHICLE(what) || ENTITY::IS_ENTITY_A_PED(what)))) {
            what = Entity{};
            for (Entity v : world(VH_WORLD_VEHICLES)) {
                if (!ENTITY::DOES_ENTITY_EXIST(v) || distance(ENTITY::GET_ENTITY_COORDS(v, TRUE), end) > 8) continue;
                const Vector3 o = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, end);
                if (std::fabs(o.x) > 1.25f || std::fabs(o.y) > 2.9f || o.z < -0.45f || o.z > 1.6f) continue;
                what = v;
                break;
            }
        }
        const bool sticks = what.valid() && ENTITY::DOES_ENTITY_EXIST(what) && (ENTITY::IS_ENTITY_A_VEHICLE(what) || ENTITY::IS_ENTITY_A_PED(what));
        asked = {Entity{}, sticks ? what : Entity{}, from, end, sticks ? ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(what, end) : Vector3{}, 0, std::clamp(d / 16.0, 0.15, 1.6), false, falls};
        state = 1;
        return true;
    }
    void presses(double now) { until = now + 2.5, nextAt = now, count = 0; }
    void looks(Ped ped, double now) {
        if (state == 3) say("C4 du joueur 2 : objet refusé"), state = 0;
        if (state == 2) {
            One o = asked;
            state = 0, o.at = now;
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o.thing, TRUE, TRUE), ENTITY::SET_ENTITY_COLLISION(o.thing, FALSE, FALSE, FALSE), ENTITY::FREEZE_ENTITY_POSITION(o.thing, TRUE);
            his.push_back(o);
            say("C4 du joueur 2 : %d lancés", int(his.size()));
        }
        for (One& o : his) {
            if (o.stuck || !ENTITY::DOES_ENTITY_EXIST(o.thing)) continue;
            const bool onIt = o.on.valid() && ENTITY::DOES_ENTITY_EXIST(o.on);
            if (onIt) o.to = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(o.on, o.by);  // la voiture roule
            const float k = float(std::clamp((now - o.at) / o.time, 0.0, 1.0)), up = float(o.time) * o.time * 1.2f * 4 * k * (1 - k);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o.thing, Vector3{o.from.x + (o.to.x - o.from.x) * k, o.from.y + (o.to.y - o.from.y) * k, o.from.z + (o.to.z - o.from.z) * k + up}, FALSE, FALSE, FALSE, 0.0f);
            if (k < 1) continue;
            o.stuck = true;
            const float high = o.falls ? ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(o.thing, FALSE) : 0;
            if (high > 0.1f && high < 60) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o.thing, Vector3{o.to.x, o.to.y, o.to.z - high + 0.03f}, FALSE, FALSE, FALSE, 0.0f);
            if (onIt) ENTITY::ATTACH_ENTITY_TO_ENTITY(o.thing, o.on, 0, o.by, Vector3{}, FALSE, FALSE, FALSE, FALSE, 2);
        }
        // Ils sautent l'un après l'autre, très vite.
        if (now > until || now < nextAt) return;
        while (!his.empty() && !ENTITY::DOES_ENTITY_EXIST(his.back().thing)) his.pop_back();
        if (his.empty()) {
            if (count) say("C4 du joueur 2 : %d sautés", count);
            until = 0;
            return;
        }
        Entity e = his.back().thing;
        his.pop_back();
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(e, TRUE);
        nextAt = now + 0.06, count++;
        ENTITY::DELETE_ENTITY(Any(&e));
        if (finite(p)) FIRE::ADD_OWNED_EXPLOSION(ped, p, 2, 1.0f, TRUE, FALSE, 1.0f);
    }
    void clears() {  // il s'en va : ses C4 aussi
        for (One& o : his) if (ENTITY::DOES_ENTITY_EXIST(o.thing)) ENTITY::DELETE_ENTITY(Any(&o.thing));
        his.clear();
    }
};

// Les armes par terre, reconnues à leur modèle : celui de chaque arme vue dans une main, près des joueurs.
struct Ground {
    std::vector<std::pair<uint32_t, uint32_t>> models;  // modèle, arme
    std::vector<std::pair<Entity, double>> refused;     // demandées il y a peu
    double learnAt = 0, lookAt = 0, toldAt = -10;
    uint32_t told = 0;
    int how = 0;  // voir Armoury::pickedHow ; 3 : lâchée
    uint32_t leftWeapon = 0;  // celle qu'il vient de lâcher : pas reprise tant qu'il ne s'est pas écarté
    Vector3 leftAt{};

    // À quelle arme est ce modèle ; 0 : pas encore vue.
    uint32_t weaponOf(uint32_t model) const {
        for (const auto& k : models) if (k.first == model) return k.second;
        return 0;
    }
    void leaves(uint32_t weapon, Vector3 at, double now) { leftWeapon = told = weapon, leftAt = at, toldAt = now, how = 3; }

    static const Known* known(uint32_t w) {
        for (const Known& k : arsenal()) if (k.hash == w) return &k;
        return nullptr;
    }
    void learns(Ped who) {
        alignas(16) uint64_t is[2]{};
        const Entity t = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(who, 0);
        if (!t.valid() || !ENTITY::DOES_ENTITY_EXIST(t)) return;
        WEAPON::GET_CURRENT_PED_WEAPON(who, Any(is), 0, FALSE);
        const Known* k0 = known(uint32_t(is[0]));
        if (!k0 || k0->kind == 4) return;  // (pas les grenades ni le C4 : une fois lancés, ils seraient repris)
        const uint32_t m = uint32_t(ENTITY::GET_ENTITY_MODEL(t));
        for (const auto& k : models) if (k.first == m) return;
        models.push_back({m, uint32_t(is[0])});
        say("arme %08X : modèle %08X", uint32_t(is[0]), m);
    }
    void looks(Ped ped, Vector3 at, bool free, double now) {
        if (g_armoury.pickedDone) told = g_armoury.pickedDone, how = g_armoury.pickedHow, toldAt = now, g_armoury.pickedDone = 0;
        if (leftWeapon && distance(at, leftAt) > 3.5f) leftWeapon = 0;
        if (now > learnAt) {
            learnAt = now + 0.4;
            for (Entity e : world(VH_WORLD_PEDS)) {
                if (!alive(e) || e == ped) continue;  // (pas lui : l'objet d'avant reste parfois dans sa main)
                const Vector3 p = ENTITY::GET_ENTITY_COORDS(e, TRUE);
                if (std::fabs(p.x - at.x) < 50 && std::fabs(p.y - at.y) < 50) learns(e);
            }
        }
        if (!free || now < lookAt) return;
        lookAt = now + 0.2;
        refused.erase(std::remove_if(refused.begin(), refused.end(), [&](const auto& r) { return now > r.second; }), refused.end());
        for (Entity e : world(VH_WORLD_OBJECTS)) {
            if (!ENTITY::DOES_ENTITY_EXIST(e)) continue;
            const Vector3 p = ENTITY::GET_ENTITY_COORDS(e, TRUE);
            if (std::hypot(p.x - at.x, p.y - at.y) > 1.2f || std::fabs(p.z - at.z) > 1.6f) continue;
            const uint32_t m = uint32_t(ENTITY::GET_ENTITY_MODEL(e));
            const auto k = std::find_if(models.begin(), models.end(), [&](const auto& x) { return x.first == m; });
            if (k == models.end() || ENTITY::IS_ENTITY_ATTACHED(e)) continue;
            if (k->second == leftWeapon && distance(p, leftAt) < 5) continue;
            if (std::any_of(refused.begin(), refused.end(), [&](const auto& r) { return r.first == e; })) continue;
            if (g_armoury.picks(e, k->second, ped)) refused.push_back({e, now + 20});
            return;
        }
    }
    void draws(double now) const {
        const double t = now - toldAt;
        const Known* k = t < 3 ? known(told) : nullptr;
        if (!k) return;
        char line[120];
        const char* const said[] = {T("Arme ramassée : %s", "Picked up: %s"), T("Munitions prises : %s", "Ammo taken: %s"),
                                    T("Tu l'as déjà, munitions au maximum : %s", "Already yours, ammo full: %s"), T("Arme lâchée : %s", "Dropped: %s")};
        std::snprintf(line, sizeof line, said[std::clamp(how, 0, 3)], k->name);
        const float light = float(std::clamp(std::min(t / 0.25, (3 - t) / 0.6), 0.0, 1.0));
        hud::text(line, hud::kW / 2, hud::kH * 0.815f, 30, 0xFFFFFF00u | uint32_t(light * 225), 1);
    }
};

struct Arms {
    std::vector<HudWeapon> list{{kFists, T("Poings", "Fists"), 0, -1, -1}};
    int at = 0;
    double readAt = 0, shotAt = 0, reloadUntil = 0;

    const Known* now() const {
        for (const Known& k : arsenal())
            if (k.hash == list[size_t(at)].hash) return &k;
        return nullptr;
    }
    bool gun() const { return list[size_t(at)].kind == 2 || list[size_t(at)].kind == 3; }

    void reads(Ped ped, double t) {
        if (t < readAt) return;
        readAt = t + 0.25;
        const uint32_t held = list[size_t(at)].hash;
        std::vector<HudWeapon> found{{kFists, T("Poings", "Fists"), 0, -1, -1}};
        VhAmmo ammo[16]{};
        const int n = std::min(pedAmmo(ped, ammo, 16), 16);
        for (const Known& k : arsenal()) {
            if (!WEAPON::IS_PED_CARRYING_WEAPON(ped, k.hash)) continue;
            HudWeapon w{k.hash, k.name, k.kind, -1, -1};
            for (int i = 0; i < n; i++)
                if (ammo[i].weapon == k.hash) w.rounds = ammo[i].rounds, w.spare = std::max(0, ammo[i].total - ammo[i].rounds);
            // (Le jeu ne compte que les armes sorties : pour une arme rangée, ce qu'on en savait.)
            for (const HudWeapon& had : list)
                if (w.rounds < 0 && had.hash == k.hash) w.rounds = had.rounds, w.spare = had.spare;
            found.push_back(w);
        }
        std::stable_sort(found.begin(), found.end(), [](const HudWeapon& a, const HudWeapon& b) { return a.kind < b.kind; });
        at = 0;
        for (size_t i = 0; i < found.size(); i++)
            if (found[i].hash == held) at = int(i);
        list = std::move(found);
    }
    void takes(Ped ped, int i) {
        if (i < 0 || i >= int(list.size())) return;
        at = i;
        reloadUntil = 0;
        refill = false;
        tried = 0, gaveUp = 0;
        say("joueur 2 prend : %s", list[size_t(i)].name);
        const uint32_t w = list[size_t(i)].hash;
        if (due == w || (!due && inHand(ped) == w && !wrong(ped, w))) return;  // déjà en main
        if (!due) oldWeapon = inHand(ped), oldModel = modelIn(ped);
        swap(ped, w, 0.25);
    }

    // Changer d'arme. D'une arme à l'autre, le jeu laisse parfois l'ancien objet dans sa main (vu par xolde) : les poings d'abord, puis la nouvelle,
    // et on regarde si l'objet est le bon ; sinon on recommence, puis l'arme lui est redonnée.
    Ground* ground = nullptr;
    uint32_t due = 0, oldWeapon = 0, oldModel = 0, gaveUp = 0;
    double dueAt = 0, checkAt = 0, peekAt = 0;
    int tried = 0;
    uint32_t letWeapon = 0;  // à lâcher
    int letStep = 0;
    double letAt = 0;
    bool swapping() const { return due || letWeapon; }
    static uint32_t inHand(Ped ped) {
        alignas(16) uint64_t is[2]{};
        WEAPON::GET_CURRENT_PED_WEAPON(ped, Any(is), 0, FALSE);
        return uint32_t(is[0]);
    }
    static uint32_t modelIn(Ped ped) {
        const Entity e = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped, 0);
        return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) ? uint32_t(ENTITY::GET_ENTITY_MODEL(e)) : 0;
    }
    bool wrong(Ped ped, uint32_t w) const {
        const uint32_t m = modelIn(ped);
        if (!m || w == kFists) return false;
        const uint32_t whose = ground ? ground->weaponOf(m) : 0;
        return whose ? whose != w : m == oldModel && oldWeapon != w;
    }
    void swap(Ped ped, uint32_t w, double wait) {
        const double t = seconds();
        due = 0;
        if (w != kFists && modelIn(ped)) {
            WEAPON::SET_CURRENT_PED_WEAPON(ped, kFists, TRUE, 0, FALSE, FALSE, 0);
            due = w, dueAt = t + wait;
        } else WEAPON::SET_CURRENT_PED_WEAPON(ped, w, TRUE, 0, FALSE, FALSE, 0);
        checkAt = t + wait + 0.9;
    }
    void swaps(Ped ped, double t) {
        if (due && t >= dueAt) {
            WEAPON::SET_CURRENT_PED_WEAPON(ped, due, TRUE, 0, FALSE, FALSE, 0);
            due = 0;
        }
        const uint32_t w = list[size_t(at)].hash;
        if (!due && !checkAt && t > peekAt) {  // de temps en temps : toujours le bon objet ?
            peekAt = t + 2;
            if (w != gaveUp && wrong(ped, w)) checkAt = t;
        }
        if (!due && checkAt && t >= checkAt) {
            checkAt = 0;
            const bool bad = wrong(ped, w);
            say("en main : %s, objet %08X%s", list[size_t(at)].name, modelIn(ped), bad ? " : PAS LE BON" : "");
            if (!bad) tried = 0;
            else if (++tried == 1) swap(ped, w, 0.6);
            else if (tried == 2) g_armoury.again = w, checkAt = t + 2;
            else gaveUp = w, tried = 0;
        }
        if (letWeapon && t >= letAt && !due) letting(ped, t);
    }

    // Lâcher une arme de la roue : prise en main d'abord, puis posée devant lui. Elle peut être reprise, par lui ou par le joueur 1.
    void lets(Ped ped, int i, double t) {
        if (letWeapon || i <= 0 || i >= int(list.size()) || !list[size_t(i)].kind) return;
        letWeapon = list[size_t(i)].hash, letStep = 0, letAt = t;
        if (i != at || inHand(ped) != letWeapon) takes(ped, i), letAt = t + 1.2;
    }
    void letting(Ped ped, double t) {
        if (!WEAPON::IS_PED_CARRYING_WEAPON(ped, letWeapon) || letStep == 2) {
            const bool gone = !WEAPON::IS_PED_CARRYING_WEAPON(ped, letWeapon);
            say("arme lâchée : %08X, %s", letWeapon, gone ? "par terre" : "le jeu refuse");
            if (gone) {
                if (ground) ground->leaves(letWeapon, ENTITY::GET_ENTITY_COORDS(ped, TRUE), t);
                at = 0, readAt = 0, due = 0, checkAt = 0;
                reads(ped, t);
                swap(ped, kFists, 0);
            } else if (ground) ground->leftWeapon = 0;
            letWeapon = 0;
            return;
        }
        if (letStep == 0) {
            if (ground && !wrong(ped, letWeapon) && inHand(ped) == letWeapon) ground->learns(ped);  // pour la reconnaître au sol
            if (ground) ground->leftWeapon = letWeapon, ground->leftAt = ENTITY::GET_ENTITY_COORDS(ped, TRUE);  // pas reprise aussitôt
            WEAPON::SET_PED_DROPS_INVENTORY_WEAPON(ped, letWeapon, Vector3{0, 1, 0}, TRUE);
        } else WEAPON::MAKE_PED_DROP_WEAPON(ped, TRUE, 0, TRUE, FALSE);
        letStep++, letAt = t + 0.5;
    }
    // Le jeu range parfois l'arme tout seul : remise en main au bout d'une seconde, pour qu'on voie celle qui est choisie.
    double awayAt = 0;
    void keeps(Ped ped, double t) {
        const uint32_t w = list[size_t(at)].hash;
        const uint32_t is = inHand(ped);
        if (t < reloadUntil || swapping() || checkAt || g_armoury.picked || is == w) {
            awayAt = 0;
            return;
        }
        if (!awayAt) awayAt = t;
        if (t - awayAt < 1) return;
        awayAt = t + 1;
        say("arme remise en main : %s (le jeu avait %08X)", list[size_t(at)].name, is);
        oldWeapon = is, oldModel = modelIn(ped);
        swap(ped, w, 0.25);
    }
    void takesKind(Ped ped, std::initializer_list<int> kinds) {
        for (int kind : kinds)
            for (size_t i = 0; i < list.size(); i++)
                if (list[i].kind == kind) return takes(ped, int(i));
    }
    void reloads(Ped ped, double t) {
        if (!gun() || t < reloadUntil || list[size_t(at)].spare == 0) return;
        WEAPON::MAKE_PED_RELOAD(ped);
        reloadUntil = t + 1.9;
        readAt = t + 1.9;  // le jeu remplit le chargeur à la fin du geste
        refill = true;
    }
    bool refill = false;
    Bombs* bombs = nullptr;  // pour le C4 : où les poser, et sur quoi
    Entity onto{};

    // Une balle (ou un jet) vers le point visé, à la cadence de l'arme.
    float recoil = 0.01f, bloom = 0;
    int trusts = 0;           // le tir du jeu : ce qu'il a donné jusqu'ici (monte quand la munition part, baisse sinon)
    struct { uint32_t weapon; int total; double at; int pellets; float spread; } sent{};
    static int total(Ped ped, uint32_t weapon) {
        VhAmmo ammo[16]{};
        const int n = std::min(pedAmmo(ped, ammo, 16), 16);
        for (int i = 0; i < n; i++)
            if (ammo[i].weapon == weapon) return ammo[i].total;
        return -1;
    }
    // Le viseur se resserre ; la balle demandée au jeu est-elle partie ?
    void settles(Ped ped, Vector3 aim, float dt, double t) {
        const float still = std::clamp(ENTITY::GET_ENTITY_SPEED(ped) / 6, 0.0f, 0.35f);
        bloom += (still - bloom) * std::min(1.0f, 5 * dt);
        if (!sent.weapon) return;
        const int is = total(ped, sent.weapon);
        if (is >= 0 && is < sent.total) {
            trusts = std::min(trusts + 1, 5);
            if (trusts == 1) say("   le tir du jeu répond en %.0f ms", (t - sent.at) * 1000);
            sent.weapon = 0;
            readAt = 0;
        } else if (t - sent.at > 0.25) {
            trusts--;
            say("   le tir du jeu n'est pas parti (%d) : balle tirée à la place", trusts);
            const uint32_t w = sent.weapon;
            sent.weapon = 0;
            if (w == list[size_t(at)].hash) bullet(ped, aim, w, 0, sent.pellets, sent.spread);
        }
    }

    // De quoi lancer, et le lancer d'avant est fini.
    bool canThrow(double t) const {
        const HudWeapon& w = list[size_t(at)];
        return w.kind == 4 && t - shotAt > 1.2 && t >= reloadUntil && !(w.rounds == 0 && w.spare <= 0) && (w.hash != kSticky || (bombs && bombs->ready()));
    }

    // Vrai quand une balle part. `stands` : à pied, arme levée, le tir du jeu (geste, flamme, son, douille) peut servir.
    bool fires(Ped ped, Vector3 aim, double t, bool stands) {
        HudWeapon& w = list[size_t(at)];
        const Known* k = now();
        if (!k || t < reloadUntil || sent.weapon || swapping()) return false;
        double every = 0.25;
        int pellets = 1;
        float spread = 0;
        recoil = 0.010f;
        if (k->kind == 4) every = 1.2, recoil = 0;
        else if (k->group == joaat("GROUP_SMG")) every = 0.09, recoil = 0.006f;
        else if (k->group == joaat("GROUP_MG")) every = 0.10, recoil = 0.008f;
        else if (k->group == joaat("GROUP_RIFLE")) every = 0.13, recoil = 0.009f;
        else if (k->group == joaat("GROUP_SHOTGUN")) every = 0.85, pellets = 6, spread = 0.05f, recoil = 0.040f;
        else if (k->group == joaat("GROUP_SNIPER")) every = 1.2, recoil = 0.050f;
        else if (k->group == joaat("GROUP_LAUNCHER") || k->group == joaat("GROUP_HEAVY")) every = 1.6, recoil = 0.045f;
        else if (k->kind == 2) every = 0.28, recoil = 0.014f;
        if (t - shotAt < every) return false;
        if (refill) {  // le geste est fini : si le jeu n'a pas rempli lui-même, on le fait
            refill = false;
            reads(ped, readAt);
            HudWeapon& r = list[size_t(at)];
            if (r.rounds == 0 && r.spare > 0) {
                const int clip = std::clamp(WEAPON::GET_MAX_AMMO_IN_CLIP(ped, r.hash), 1, 500), all = r.spare;
                if (pedAmmoSet(ped, r.hash, std::min(clip, all), all)) r.rounds = std::min(clip, all), r.spare = all - r.rounds;
            }
            return false;
        }
        if (w.rounds == 0 && k->kind == 4 && w.spare > 0) w.rounds = 1, w.spare--;  // un lancer à la fois : le suivant est pris dans la réserve
        if (w.rounds == 0) return reloads(ped, t), false;
        shotAt = t;
        const float loose = bloom * 0.022f;  // plus il tire vite ou marche, moins c'est précis
        bloom = std::min(1.0f, bloom + recoil * 14);
        if (stands && k->kind != 4 && trusts > -3) {
            const int had = total(ped, w.hash);
            if (had > 0) {
                const float d = distance(ENTITY::GET_ENTITY_COORDS(ped, TRUE), aim) * loose;
                const auto off = [&] { return d * (float(std::rand() % 2001) / 1000.0f - 1.0f); };
                PED::_SHOOT_TRIGGER_AT_COORDS(ped, Vector3{aim.x + off(), aim.y + off(), aim.z + off()}, TRUE, 0.0f, 0, 0.0f);
                sent = {w.hash, had, t, pellets, spread};
                return true;
            }
        }
        const bool gone = w.hash == kSticky ? bombs && bombs->throws(ped, aim, onto) : bullet(ped, aim, w.hash, k->kind == 4 ? 4 : 0, pellets, spread + loose);
        if (gone && w.rounds > 0 && pedAmmoSet(ped, w.hash, w.rounds - 1, w.rounds - 1 + w.spare)) w.rounds--;
        return gone;
    }
    bool bullet(Ped ped, Vector3 aim, uint32_t weapon, int kind, int pellets, float spread) {
        Vector3 from = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        from.z += 0.45f;
        const Entity thing = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped, 0);
        if (thing.valid() && ENTITY::DOES_ENTITY_EXIST(thing)) {
            const Vector3 g = ENTITY::GET_ENTITY_COORDS(thing, TRUE);
            if (finite(g) && distance(g, from) < 2) from = g;
        }
        const float d = distance(from, aim);
        if (d < 0.6f) return false;
        // (Un peu devant l'arme, pour ne pas toucher la main ou la portière.)
        const float step = std::min(0.45f, d * 0.5f) / d;
        from = Vector3{from.x + (aim.x - from.x) * step, from.y + (aim.y - from.y) * step, from.z + (aim.z - from.z) * step};
        for (int i = 0; i < pellets; i++) {
            const auto off = [&] { return spread * d * (float(std::rand() % 2001) / 1000.0f - 1.0f); };
            Vector3 to{aim.x + (aim.x - from.x) * 0.1f, aim.y + (aim.y - from.y) * 0.1f, aim.z + (aim.z - from.z) * 0.1f};
            if (spread > 0) to.x += off(), to.y += off(), to.z += off() * 0.5f;
            if (kind == 4) to.z += d * 0.12f;
            MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, kind == 4 ? 0 : 25, TRUE, weapon, ped, TRUE, -1.0f, FALSE);
        }
        return true;
    }
};

// Les bras levés vers le point visé, en marchant ou sur place. L'ordre n'est redonné que si le but change : chaque ordre relève l'arme.
// Le geste du lancer. Le jeu n'en a pas pour un personnage comme lui : c'est son lancer de baseball, d'une main. L'objet part quand la main
// va vite vers l'avant. Si le geste ne vient pas, l'objet part quand même.
struct Toss {
    bool on = false, gone = false, seen = false;
    double since = 0;
    float was = 0;
    Vector3 way{};

    static int dict() { return int(joaat("gameplay@sports@baseball@proto@shots@quick_shots@med")); }
    static int clip() { return int(joaat("shot_fwd_0")); }
    static bool ready() {  // chargé dès qu'il tient quelque chose à lancer
        if (STREAMING::HAS_ANIM_DICT_LOADED(dict())) return true;
        STREAMING::REQUEST_ANIM_DICT(dict());
        return false;
    }
    // Jusqu'où sa main est devant lui.
    float reach(Ped ped) const {
        const Vector3 h = PED::GET_PED_BONE_COORDS(ped, 22798, Vector3{}), p = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        return finite(h) ? (h.x - p.x) * way.x + (h.y - p.y) * way.y : 0;
    }
    void begins(Ped ped, Vector3 at, Vector3 aim, double t) {
        const float dx = aim.x - at.x, dy = aim.y - at.y, n = std::max(0.1f, std::hypot(dx, dy));
        way = Vector3{dx / n, dy / n, 0};
        ENTITY::SET_ENTITY_HEADING(ped, std::atan2(-dx, dy));
        // Le réglage attendu par le jeu, lu à partir de +8 (ViceMenu, playClip) : geste, vitesse, fondus, durée, une seule fois.
        alignas(16) uint8_t b[0x100]{};
        const auto put = [&](int to, const void* v, size_t size) { std::memcpy(b + 8 + to, v, size); };
        const uint32_t ids[]{uint32_t(dict()), uint32_t(clip())};
        const float one = 1, blend = 0.125f, none = -1;
        const int32_t whole = -1;
        const uint64_t flags[]{0, 1, 0x8000};
        put(0, ids, 8), put(12, &one, 4), put(16, &one, 4), put(24, &blend, 4), put(28, &blend, 4), put(32, &whole, 4), put(48, flags, 24), put(72, &none, 4);
        TASK::CLEAR_PED_TASKS(ped, TRUE, FALSE);
        TASK::PLAY_ENTITY_SCRIPTED_ANIM(ped, Any(b));
        on = true, gone = seen = false, since = t, was = reach(ped);
    }
    // Vrai à l'image où l'objet doit partir.
    bool leaves(Ped ped, float dt, double t) {
        const bool plays = ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict(), clip(), 3) != 0;
        seen |= plays;
        const double in = t - since;
        const float is = reach(ped), fast = (is - was) / std::max(dt, 0.005f);
        was = is;
        if (gone) {
            if ((!plays && in > 0.3) || in > 1.5) ends(ped);
            return false;
        }
        const bool thrown = in > 0.12 && fast > 2.5f && is > 0.2f, none = !seen && in > 0.3, late = in > 0.7 || (seen && !plays);
        if (!thrown && !none && !late) return false;
        gone = true;
        say("lancer : parti après %.2f s (%s), main à %.2f m, %.1f m/s", in, thrown ? "avec la main" : none ? "sans geste" : "sans attendre", is, fast);
        return true;
    }
    void ends(Ped ped) {
        if (on && seen) TASK::STOP_ANIM_TASK(ped, dict(), clip(), 0.2f);
        on = false;
    }
};

struct Stance {
    bool on = false, walks = false;
    double at = 0, first = 0;  // le dernier ordre ; depuis quand il vise
    Vector3 go{}, aim{};

    void holds(Ped ped, Vector3 at0, Vector3 target, float yaw, const Pad& pad, double t) {
        const bool walking = std::hypot(pad.lx, pad.ly) > 0.28f;
        Vector3 to;
        if (walking) {
            const float h = wrap(yaw + std::atan2(-pad.lx, pad.ly));
            to = Vector3{at0.x - std::sin(h) * 3, at0.y + std::cos(h) * 3, at0.z};
        } else {  // un but lointain à l'allure 0 : arriver ferait baisser les bras
            const float dx = target.x - at0.x, dy = target.y - at0.y, n = std::max(0.1f, std::hypot(dx, dy));
            to = Vector3{at0.x + dx / n * 20, at0.y + dy / n * 20, at0.z};
        }
        ENTITY::SET_ENTITY_HEADING(ped, std::atan2(-(target.x - at0.x), target.y - at0.y));
        // Le point visé, ramené à trente mètres : seul l'angle compte, pas la profondeur qui saute d'un mur à l'autre.
        const float far_ = std::max(1.0f, distance(at0, target));
        if (far_ > 3) target = Vector3{at0.x + (target.x - at0.x) / far_ * 30, at0.y + (target.y - at0.y) / far_ * 30, at0.z + (target.z - at0.z) / far_ * 30};
        const bool moved = std::fabs(to.x - go.x) + std::fabs(to.y - go.y) > (walking ? 1.0f : 6.0f);
        const float slack = std::max(0.25f, distance(at0, target) * 0.035f);
        if (!on || walking != walks || moved || (distance(target, aim) > slack && t - at > 0.12) || t - at > 3.5) {
            TASK::TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(ped, to, target, walking ? 1.0f : 0.0f, 0.5f, 0, 0, 0, Entity{});
            if (!on) first = t;
            on = true, walks = walking, at = t, go = to, aim = target;
        }
    }
};

// Ce qu'il y a juste devant lui : un muret à escalader, un mur où se couvrir. Demandé une image, lu une des suivantes.
struct Feel {
    enum What { kNone, kJump, kCover } want = kNone;
    int probe = 0;
    double at = 0;

    void asks(What what, Ped ped, Vector3 from, float reach, double t) {
        const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(ped);
        want = what, at = t;
        probe = SHAPETEST::START_SHAPE_TEST_LOS_PROBE(from, Vector3{from.x + f.x * reach, from.y + f.y * reach, from.z}, -1, ped, 7);
    }
    // Rend ce qui était demandé quand la réponse est là.
    What answers(bool* hit, Vector3* where, double t) {
        if (want == kNone) return kNone;
        alignas(16) uint64_t h[2]{}, end[2]{}, normal[2]{}, entity[2]{};
        const int status = probe ? int(SHAPETEST::GET_SHAPE_TEST_RESULT(probe, Any(h), Any(end), Any(normal), Any(entity), FALSE)) : 0;
        if (status == 1 && t - at < 0.25) return kNone;
        std::memcpy(where, end, 12);
        const Entity what{entity[0], entity[1]};
        *hit = status == 2 && (h[0] & 0xFF) && finite(*where) && !(what.valid() && ENTITY::IS_ENTITY_A_PED(what));
        const What was = want;
        want = kNone, probe = 0;
        return was;
    }
};

// ---- Les véhicules ------------------------------------------------------------------------------------------------------------------------

struct Ride {
    Vehicle nearby{}, target{}, mine{};  // le plus proche ; celui où il monte ; celui qu'il conduit (gardé pour lui)
    int seat = -1;
    double lookedAt = 0, since = 0, leftAt = -10, actionAt = 0;
    int action = 0, lights = 0;
    float steer = 0, speed = 0;
    bool forced = false, big = false;

    static Vehicle of(Ped ped) { return PED::IS_PED_IN_ANY_VEHICLE(ped, FALSE, FALSE, FALSE) ? PED::GET_VEHICLE_PED_IS_USING(ped, FALSE) : Vehicle{}; }

    // Le jeu ne donne que la vitesse sans son sens : le sens vient du chemin parcouru le long du capot.
    void measures(Ped ped, Vehicle v, Vector3 at, Vector3 nose, double t) {
        const float is = ENTITY::GET_ENTITY_SPEED(v);
        if (!(sized == v)) {
            sized = v;
            const float up = ENTITY::GET_ENTITY_COORDS(ped, TRUE).z - ENTITY::GET_ENTITY_COORDS(v, TRUE).z;
            big = up > 0.75f || VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v) > 5;
            say("véhicule : assis à %.2f m du milieu%s", up, big ? ", grand" : "");
        }
        const float along = (at.x - was.x) * nose.x + (at.y - was.y) * nose.y;
        if (t - wasAt > 0.5) was = at, wasAt = t, back = false;
        else if (std::fabs(along) > 0.05f) back = along < 0, was = at, wasAt = t;
        speed = back ? -is : is;
    }
    Vehicle sized{};
    double toldAt = 0, stuckAt = 0;
    int tries = 0;
    Vector3 was{};
    double wasAt = 0;
    bool back = false;

    void looks(Ped ped, Vector3 at, Ped first, double t) {
        if (t - lookedAt < 0.3) return;
        lookedAt = t;
        nearby = Vehicle{};
        float best = 6.5f;
        for (Entity v : world(VH_WORLD_VEHICLES)) {
            const float d = distance(ENTITY::GET_ENTITY_COORDS(v, TRUE), at);
            // (La distance va au milieu : un bus ou un camion se prend de plus loin.)
            const float size = d < 11 && VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v) > 5 ? 4.0f : 0.0f;
            if (d - size < best && !ENTITY::IS_ENTITY_DEAD(v)) best = d - size, nearby = v;
        }
    }

    bool entering() const { return target.valid(); }

    void enters(Ped ped, Ped first, double t) {
        if (!nearby.valid() || !ENTITY::DOES_ENTITY_EXIST(nearby)) return;
        const Vehicle his = of(first);
        seat = -1;
        if (his.valid() && his == nearby) {
            const int most = std::clamp(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(nearby), 0, 16);
            for (int s = 0; s < most && seat < 0; s++)
                if (VEHICLE::IS_VEHICLE_SEAT_FREE(nearby, s)) seat = s;
            if (seat < 0) return say("véhicule du joueur 1 : plus de place");
        } else {
            const int lock = VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(nearby);
            if (lock > 1) VEHICLE::SET_VEHICLE_DOORS_LOCKED(nearby, 1);
            say("joueur 2 : véhicule %s, serrure %d", alive(VEHICLE::GET_PED_IN_VEHICLE_SEAT(nearby, -1)) ? "occupé" : "vide", lock);
        }
        target = nearby;
        since = t;
        forced = false;
        TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
        TASK::TASK_ENTER_VEHICLE(ped, target, 10000, seat, 2.0f, 1);
    }

    // Il monte. Vrai tant que le jeu joue le geste.
    bool climbs(Ped ped, const Pad& pad, double t) {
        if (!entering()) return false;
        const double long_ = t - since;
        if (!ENTITY::DOES_ENTITY_EXIST(target)) return target = Vehicle{}, false;
        if (of(ped) == target) {
            say("joueur 2 est monté, place %d, en %.1f s%s", seat, long_, forced ? " (posé dedans)" : "");
            target = Vehicle{};
            leftAt = -10;
            action = 0, steer = 0;
            return false;
        }
        const bool again = pad.pressed & kY, pushes = std::hypot(pad.lx, pad.ly) > 0.7f;
        if (long_ > 0.6 && (again || pushes)) {
            TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
            target = Vehicle{};
            say("joueur 2 renonce au véhicule");
            return false;
        }
        if (long_ > 7 && !forced) {  // le chemin ou la porte ne va pas : posé à sa place
            forced = true;
            const Ped there = VEHICLE::GET_PED_IN_VEHICLE_SEAT(target, seat);
            if (there.valid() && there != ped) TASK::TASK_LEAVE_VEHICLE(there, target, 16, Entity{}, 0, 0);
            else PED::SET_PED_INTO_VEHICLE(ped, target, seat);
        }
        if (long_ > 8 && forced && VEHICLE::IS_VEHICLE_SEAT_FREE(target, seat)) PED::SET_PED_INTO_VEHICLE(ped, target, seat);
        if (long_ > 10) {
            TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
            target = Vehicle{};
            say("joueur 2 n'a pas pu monter");
            return false;
        }
        return true;
    }

    void frees() {
        if (mine.valid() && ENTITY::DOES_ENTITY_EXIST(mine)) {
            VEHICLE::SET_VEHICLE_EXCLUSIVE_DRIVER(mine, Entity{}, 0);
            VEHICLE::SET_VEHICLE_STEER_BIAS(mine, 0);
        }
        mine = Vehicle{};
        action = 0, steer = 0;
    }
    void leaves(Ped ped, Vehicle v, double t) {
        frees();
        leftAt = t;
        TASK::TASK_LEAVE_VEHICLE(ped, v, 0, Entity{}, 0, 0);
        say("joueur 2 descend à %.1f m/s", speed);
    }

    void starts(Vehicle v) {
        ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
        VEHICLE::SET_VEHICLE_UNDRIVEABLE(v, FALSE);
        VEHICLE::SET_VEHICLE_HANDBRAKE(v, FALSE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    }

    void drives(Ped ped, Vehicle v, const Pad& pad, float dt, double t) {
        if (!(mine == v)) {
            frees();
            mine = v;
            VEHICLE::SET_VEHICLE_EXCLUSIVE_DRIVER(v, ped, 0);  // le joueur 1 monte à côté, il ne prend pas le volant
            starts(v);
            stuckAt = t, tries = 0;
        }
        const float gas = pad.rt, brake = pad.lt;
        int want = 1;  // rouler sur l'élan
        if (pad.pressed & kRight) {  // phares : selon l'heure, allumés, éteints
            lights = (lights + 1) % 3;
            VEHICLE::SET_VEHICLE_LIGHTS(v, lights == 1 ? 2 : lights == 2 ? 1 : 0);
        }
        if (pad.pressed & kL3) {  // la sirène, si le véhicule en a une (le jeu n'offre pas le klaxon)
            VEHICLE::SET_VEHICLE_SIREN(v, !VEHICLE::IS_VEHICLE_SIREN_ON(v));
            say("sirène : %s", VEHICLE::IS_VEHICLE_SIREN_ON(v) ? "allumée" : "non");
        }
        if (pad.buttons & kA) want = 6;
        else if (gas > 0.12f) want = gas > 0.65f ? 34 : 9;
        else if (brake > 0.12f) want = speed > 1.5f ? 24 : 28;
        const bool released = (action == 34 && want == 9) || ((action == 9 || action == 34) && want == 1);
        if (want != action || t - actionAt > 0.4) {
            TASK::TASK_VEHICLE_TEMP_ACTION(ped, v, want, 1500);
            action = want;
            actionAt = t;
        }
        // La pédale au plus juste, quand le jeu la prend.
        BOOL took = -1;
        if (want == 34 || want == 9) took = vehiclePedal(v, VH_PEDAL_GAS, gas, 100);
        else if (want == 24) took = vehiclePedal(v, VH_PEDAL_BRAKE, brake, 100);
        if (t - toldAt > 1) {
            toldAt = t;
            say("   roulable %d, moteur à %.0f, pédale %s, gaz %.2f frein %.2f", int(VEHICLE::IS_VEHICLE_DRIVEABLE(v, FALSE, FALSE)), VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v), took < 0 ? "-" : took ? "prise" : "refusée", gas, brake);
        }
        // Les gaz ouverts et rien ne bouge : garé frein serré, moteur coupé ou figé par le jeu.
        if (std::fabs(speed) > 0.3f || std::max(gas, brake) < 0.3f) stuckAt = t;
        else if (t - stuckAt > 1) {
            stuckAt = t;
            starts(v);
            if (++tries == 2) {  // reposé sur ses roues à la même place : la physique du jeu le reprend
                Vector3 here = ENTITY::GET_ENTITY_COORDS(v, TRUE);
                here.z += 0.1f;
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, here, FALSE, FALSE, FALSE, 0.0f);
                VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
                PED::SET_PED_INTO_VEHICLE(ped, v, -1);
            } else if (tries == 4) {
                VEHICLE::SET_VEHICLE_EXCLUSIVE_DRIVER(v, Entity{}, 0);
                VEHICLE::SET_VEHICLE_STEER_BIAS(v, 0);
            }
            ENTITY::SET_ENTITY_DYNAMIC(v, TRUE);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, gas > brake ? 2.5f : -2.5f, FALSE);
            say("   le véhicule ne part pas (%d) : réveillé et poussé, %.2f m/s", tries, ENTITY::GET_ENTITY_SPEED(v));
        }
        const float push = std::fabs(pad.lx) < 0.1f ? 0 : std::min(1.0f, (std::fabs(pad.lx) - 0.1f) / 0.9f);
        const float calm = 1.0f / (1.0f + 0.11f * std::max(0.0f, std::fabs(speed) - 5.0f));
        const float to = -std::copysign(0.68f * push * (0.45f + 0.55f * push) * calm, pad.lx);
        if (released && push == 0) steer = 0;
        const float most = (std::fabs(to) < std::fabs(steer) || to * steer < 0 ? 9.0f : 2.6f) * dt;
        steer += std::clamp(to - steer, -most, most);
        VEHICLE::SET_VEHICLE_STEER_BIAS(v, steer);
    }
};
