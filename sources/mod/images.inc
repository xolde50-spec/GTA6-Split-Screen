// La caméra du joueur 2 à toutes les images du jeu. À deux vues, ViceHook ne fait pas vivre les mods à chaque image (chez xolde, 275 fois sur 348) : le
// personnage ou son véhicule avançait alors sans sa caméra, et l'image sautait. Au moment où le jeu lit les manettes, une fois par image, la caméra est
// avancée d'autant que lui ; quand le mod passe, il la donne exacte. Lu dans game_scarlett_master.exe 1.0.2.1 : avec un autre jeu, les octets
// ne sont pas les mêmes, rien n'est branché, et la caméra reste celle de la version 1.0.
//
// Copyright (C) 2026 xolde. GPL-3.0-or-later.

// Comment elle est posée : autour de `look`, tournée de `turned` et `up`, à `r` mètres, décalée de `by`.
struct Pose {
    Vector3 look{};
    float turned = 0, up = 0, r = 0, by = 0, lens = 50;
    Camera camera() const {
        const float c = std::cos(up), s = std::sin(up), ct = std::cos(turned), st = std::sin(turned);
        const float f[3]{-st * c, ct * c, -s};
        return Camera{{ct, st, 0}, {f[0], f[1], f[2]}, {-st * s, ct * s, c},
                      {look.x - f[0] * r + ct * by, look.y - f[1] * r + st * by, look.z - f[2] * r + 0.10f}, lens};
    }
};

namespace images {
using ReadFn = BOOL (*)(const void*, void*, size_t);
ReadFn reads;
uint8_t* (*bodyIs)(Entity*);
void (*game)();
SRWLOCK lock = SRWLOCK_INIT;
struct Held {
    Pose pose;
    uint8_t* of;       // le corps du personnage, ou de son véhicule
    float place[3];    // où il était quand le mod l'a dit
    float turns, tilts;  // ce que le stick fait tourner par seconde
    double at;
    bool on, used;     // `used` : une image est déjà passée depuis
} held{};
std::atomic<int> all{0}, missed{0};

// Dite par le mod ; null : plus de caméra.
void tells(const Pose* pose, Entity of, float turns, float tilts) {
    Held h{};
    if (pose && game && of.valid()) {
        h.of = bodyIs(&of);
        h.on = h.of && reads(h.of + 0x70, h.place, sizeof(h.place));
        h.pose = *pose, h.turns = turns, h.tilts = tilts, h.at = seconds();
    }
    const Camera c = pose ? pose->camera() : Camera{};
    AcquireSRWLockExclusive(&lock);
    held = h;
    looksFrom(pose ? &c : nullptr);
    ReleaseSRWLockExclusive(&lock);
}
// À chaque image du jeu.
void comes() {
    game();
    AcquireSRWLockExclusive(&lock);
    float now[3];
    const double late = seconds() - held.at;
    if (held.on && late < 0.25 && reads(held.of + 0x70, now, sizeof(now))) {
        all++, missed += held.used, held.used = true;
        const float d[3]{now[0] - held.place[0], now[1] - held.place[1], now[2] - held.place[2]};
        if (std::fabs(d[0]) + std::fabs(d[1]) + std::fabs(d[2]) < 15) {  // (pas un déplacement d'un coup, ni une place illisible)
            Pose p = held.pose;
            p.look.x += d[0], p.look.y += d[1], p.look.z += d[2];
            p.turned += held.turns * float(late), p.up += held.tilts * float(late);
            const Camera c = p.camera();
            looksFrom(&c);
        }
    }
    ReleaseSRWLockExclusive(&lock);
}
void starts() {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    const auto find = [&](const char* name) { return hook ? reinterpret_cast<void*>(GetProcAddress(hook, name)) : nullptr; };
    const auto base = reinterpret_cast<void* (*)()>(find("getGameBase"));
    const auto install = reinterpret_cast<int (*)(HMODULE, void*, void*, void**, const void*, int)>(find("hookInstall"));
    reads = reinterpret_cast<ReadFn>(find("memRead"));
    uint8_t* const game0 = base ? static_cast<uint8_t*>(base()) : nullptr;
    if (!game0 || !install || !reads) return void(say("caméra à chaque image : ViceHook trop ancien"));
    static const uint8_t kFrame[]{0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x0D, 0xAC, 0xC2, 0x9A, 0x06, 0xE8, 0x4F, 0x92, 0xE3, 0xFB, 0xE8, 0x7A, 0x99, 0x23, 0xFD};
    static const uint8_t kBody[]{0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48, 0x89, 0xC6, 0x48, 0x8B, 0x00, 0xBA, 0x59, 0x16, 0x82, 0x94};
    uint8_t is[sizeof(kBody)]{};
    if (!reads(game0 + 0x526E340, is, sizeof(is)) || std::memcmp(is, kBody, sizeof(is))) return void(say("caméra à chaque image : autre version du jeu"));
    bodyIs = reinterpret_cast<uint8_t* (*)(Entity*)>(game0 + 0x526E340);
    const int id = install(g_module, game0 + 0x41CB8E0, reinterpret_cast<void*>(comes), reinterpret_cast<void**>(&game), kFrame, sizeof(kFrame));
    if (id <= 0) game = nullptr;
    say("caméra à chaque image : %s", id > 0 ? "oui" : "refusée");
}
}  // namespace images
