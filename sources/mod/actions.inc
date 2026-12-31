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
};
Armoury g_armoury;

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
        WEAPON::SET_CURRENT_PED_WEAPON(ped, list[size_t(i)].hash, TRUE, 0, FALSE, FALSE, 0);
        say("joueur 2 prend : %s", list[size_t(i)].name);
    }
    // Le jeu range parfois l'arme tout seul : remise en main au bout d'une seconde, pour qu'on voie celle qui est choisie.
    double awayAt = 0;
    void keeps(Ped ped, double t) {
        const uint32_t w = list[size_t(at)].hash;
        alignas(16) uint64_t is[2]{};
        WEAPON::GET_CURRENT_PED_WEAPON(ped, Any(is), 0, FALSE);
        if (t < reloadUntil || uint32_t(is[0]) == w) {
            awayAt = 0;
            return;
        }
        if (!awayAt) awayAt = t;
        if (t - awayAt < 1) return;
        awayAt = t + 1;
        say("arme remise en main : %s (le jeu avait %08X)", list[size_t(at)].name, uint32_t(is[0]));
        WEAPON::SET_CURRENT_PED_WEAPON(ped, w, TRUE, 0, FALSE, FALSE, 0);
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

    // Vrai quand une balle part. `stands` : à pied, arme levée, le tir du jeu (geste, flamme, son, douille) peut servir.
    bool fires(Ped ped, Vector3 aim, double t, bool stands) {
        HudWeapon& w = list[size_t(at)];
        const Known* k = now();
        if (!k || t < reloadUntil || sent.weapon) return false;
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
        const bool gone = bullet(ped, aim, w.hash, k->kind == 4 ? 4 : 0, pellets, spread + loose);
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
