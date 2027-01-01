// L'affichage du joueur 2 et sa roue d'armes, dessinés dans la moitié du bas de l'écran (ecranpartage.cpp l'inclut).
//
// Tout est compté en points d'une image de 2560 x 1440 : l'affichage d'un écran entier, à l'échelle 1/2. La moitié du joueur 2 va de y = 720 à 1440.

struct HudWeapon {
    uint32_t hash;
    const char* name;
    int kind;           // 0 poings, 1 mêlée, 2 arme de poing, 3 arme longue, 4 à lancer
    int rounds, spare;  // -1 : pas de munitions
};
#include "armes-images.inc"

struct HudState {
    float health, armour;  // 0 à 1
    bool aiming, touched, reloading;
    bool inCar, driver;
    float speed;  // m/s
    Vector3 at;
    float yaw, turned;  // cap de la caméra ; de combien le joueur est tourné par rapport à elle
    bool firstThere;
    Vector3 firstAt;
    int stars;
    int weapon;
    const std::vector<HudWeapon>* weapons;
    bool radar;  // dessiner notre petit radar
    bool map;    // celle du jeu est là
    float mapLight;  // et combien on en voit (elle apparaît et s'efface doucement)
    float spread, mark;  // l'écart du viseur (0 à 1) ; secondes depuis la dernière balle qui a touché
    bool killed;
};

namespace hud {

constexpr float kW = 2560, kH = 1440, kTurn = 6.2831853f;
constexpr uint32_t kWhite = 0xFFFFFFFF, kSoft = 0xD5D8E0FF, kDim = 0x9A9EAAFF, kPanel = 0x0B0D13B0, kPink = 0xFF5FA2FF, kGreen = 0x7FD48CFF, kRed = 0xF0524FFF,
                   kBlue = 0x62B4F0FF, kGold = 0xFFD166FF;

inline void rect(float x, float y, float w, float h, uint32_t c) { drawRect(x / kW, y / kH, w / kW, h / kH, c); }
inline void line(float x1, float y1, float x2, float y2, float wide, uint32_t c) { drawLine(x1 / kW, y1 / kH, x2 / kW, y2 / kH, wide / kH, c); }
inline void poly(const float* points, int n, uint32_t c) {
    float to[128];
    n = std::min(n, 64);
    for (int i = 0; i < n; i++) to[2 * i] = points[2 * i] / kW, to[2 * i + 1] = points[2 * i + 1] / kH;
    drawPoly(to, n, c);
}
inline float wide(const char* text, float size) { return getTextWidth(text, size / kH) * kW; }
// Avec une ombre : l'image dessous peut être claire.
inline void text(const char* what, float x, float y, float size, uint32_t c, int align) {
    drawText(what, (x + 1.5f) / kW, (y + 1.5f) / kH, size / kH, 0x000000C0, align);
    drawText(what, x / kW, y / kH, size / kH, c, align);
}
// Un peu plus petit s'il est trop long, puis coupé, sans casser une lettre accentuée.
inline void fits(const char* what, float x, float y, float size, uint32_t c, int align, float most, bool shadow = true) {
    const auto text = [&](const char* t, float tx, float ty, float ts, uint32_t tc, int ta) {
        if (shadow) hud::text(t, tx, ty, ts, tc, ta);
        else drawText(t, tx / kW, ty / kH, ts / kH, tc, ta);
    };
    if (const float w = wide(what, size); w > most) {
        const float less = std::max(0.8f, most / w * 0.99f);
        y += size * (1 - less) / 2;
        size *= less;
    }
    if (wide(what, size) <= most) return text(what, x, y, size, c, align);
    char cut[96];
    size_t n = std::min(std::strlen(what), sizeof(cut) - 4);
    do {
        while (n && (what[n] & 0xC0) == 0x80) n--;
        std::memcpy(cut, what, n);
        std::memcpy(cut + n, "…", 4);
    } while (wide(cut, size) > most && n-- > 1);
    text(cut, x, y, size, c, align);
}
inline void disc(float x, float y, float r, uint32_t c) {
    float p[48];
    for (int i = 0; i < 24; i++) p[2 * i] = x + r * std::sin(i * kTurn / 24), p[2 * i + 1] = y - r * std::cos(i * kTurn / 24);
    poly(p, 24, c);
}
// Un morceau d'anneau ; les angles partent du haut, dans le sens des aiguilles.
inline void slice(float x, float y, float inner, float outer, float from, float to, uint32_t c) {
    constexpr int kSteps = 31;
    float p[4 * (kSteps + 1)];
    for (int i = 0; i <= kSteps; i++) {
        const float a = from + (to - from) * i / kSteps;
        p[2 * i] = x + outer * std::sin(a), p[2 * i + 1] = y - outer * std::cos(a);
        const int back = 2 * kSteps + 1 - i;
        p[2 * back] = x + inner * std::sin(a), p[2 * back + 1] = y - inner * std::cos(a);
    }
    poly(p, 2 * (kSteps + 1), c);
}
inline void star(float x, float y, float r, uint32_t c) {
    float p[20];
    for (int i = 0; i < 10; i++) {
        const float a = i * kTurn / 10, out = i % 2 ? r * 0.42f : r;
        p[2 * i] = x + out * std::sin(a), p[2 * i + 1] = y - out * std::cos(a);
    }
    poly(p, 10, c);
}
inline void ammo(const HudWeapon& w, char (&out)[32]) {
    if (w.rounds < 0) out[0] = 0;
    else if (w.kind == 4) std::snprintf(out, sizeof(out), "x%d", w.rounds + std::max(0, w.spare));
    else if (w.spare < 0) std::snprintf(out, sizeof(out), "%d", w.rounds);
    else std::snprintf(out, sizeof(out), "%d / %d", w.rounds, w.spare);
}

// La police étroite du jeu, ou ce qui lui ressemble le plus dans Windows.
inline void narrow(const char* what, float x, float y, float size, uint32_t c, int align, float most = 1e6f) {
    if (const float w = getTextWidthFont(what, size / kH, 2) * kW; w > most) {
        const float less = most / w;
        y += size * (1 - less) / 2, size *= less;
    }
    drawTextFont(what, (x + 1) / kW, (y + 1) / kH, size / kH, 0x00000090, align, 2);
    drawTextFont(what, x / kW, y / kH, size / kH, c, align, 2);
}
// Le nom en majuscules, accents français compris.
inline void upper(const char* what, char (&out)[96]) {
    size_t n = 0;
    for (; what[n] && n + 1 < sizeof(out); n++) {
        const unsigned char c = static_cast<unsigned char>(what[n]), was = n ? static_cast<unsigned char>(what[n - 1]) : 0;
        out[n] = char(c >= 'a' && c <= 'z' ? c - 32 : was == 0xC3 && c >= 0xA0 && c != 0xB7 && c != 0xBF ? c - 32 : c);
    }
    out[n] = 0;
}

// Les dessins des armes, pris dans les fichiers du jeu de la personne.
struct Picture {
    uint32_t hash;
    int wheel = -2, corner = -2;  // -2 : pas encore là, -1 : il n'y en a pas
    double again = 0;
};
inline const Picture& picture(uint32_t hash, double now) {
    static std::vector<Picture> all;
    auto it = std::find_if(all.begin(), all.end(), [&](const Picture& p) { return p.hash == hash; });
    if (it == all.end()) {
        all.push_back({hash});
        it = all.end() - 1;
        const auto known = std::find_if(std::begin(kWeaponPictures), std::end(kWeaponPictures), [&](const auto& k) { return k.hash == hash; });
        if (known == std::end(kWeaponPictures)) it->wheel = it->corner = -1;
        else if (!known->corner) it->corner = -1;
    }
    if ((it->wheel == -2 || it->corner == -2) && now >= it->again) {
        it->again = now + 0.25;
        for (const auto& k : kWeaponPictures) {
            if (k.hash != hash) continue;
            char name[48];
            const auto asks = [&](uint64_t key, int& to) {
                if (to != -2) return;
                std::snprintf(name, sizeof(name), "game-picture:#%016llx", static_cast<unsigned long long>(key));
                to = createTexture(name);
                if (to >= 0) preloadTextures(&to, 1);
                else if (to == -1) say("dessin de l'arme %08X absent (%s)", hash, name);
            };
            asks(k.wheel, it->wheel);
            asks(k.corner, it->corner);
        }
    }
    return *it;
}
// Au milieu d'un cadre, sans le déformer.
inline bool within(int image, float x, float y, float w, float h, float opacity) {
    int iw = 0, ih = 0;
    if (image < 0 || !getImageInfo(image, &iw, &ih, nullptr, nullptr) || iw <= 0 || ih <= 0) return false;
    const float k = std::min(w / iw, h / ih);
    drawImage(image, (x + (w - iw * k) / 2) / kW, (y + (h - ih * k) / 2) / kH, iw * k / kW, ih * k / kH, opacity);
    return true;
}

}  // namespace hud

struct Hud {
    static constexpr float kLeft = 28, kBottom = 1440 - 26, kRadarW = 216, kRadarH = 136;

    static void radar(const HudState& s) {
        const float x = kLeft, y = kBottom - kRadarH, cx = x + kRadarW / 2, cy = y + kRadarH * 0.62f;
        const float metres = s.inCar ? 180.0f : 90.0f, scale = kRadarW / 2 / metres;
        hud::rect(x - 2, y - 2, kRadarW + 4, kRadarH + 4, 0xFFFFFF38);
        hud::rect(x, y, kRadarW, kRadarH, 0x12161FD8);
        const float ax = -std::sin(s.yaw), ay = std::cos(s.yaw), rx = std::cos(s.yaw), ry = std::sin(s.yaw);
        const auto place = [&](float wx, float wy, float& px, float& py) {
            const float dx = wx - s.at.x, dy = wy - s.at.y;
            px = cx + (dx * rx + dy * ry) * scale;
            py = cy - (dx * ax + dy * ay) * scale;
        };
        const auto edge = [&](float& px, float& py, float in) {  // ce qui est trop loin reste au bord
            const float dx = px - cx, dy = py - cy;
            float k = 1;
            if (dx) k = std::min(k, ((dx > 0 ? x + kRadarW - in : x + in) - cx) / dx);
            if (dy) k = std::min(k, ((dy > 0 ? y + kRadarH - in : y + in) - cy) / dy);
            px = cx + dx * k, py = cy + dy * k;
        };
        float px, py;
        if (HUD::IS_WAYPOINT_ACTIVE()) {
            const Vector3 there = MAP::_GET_WAYPOINT_COORDS();
            if (std::isfinite(there.x) && std::isfinite(there.y) && (there.x != 0 || there.y != 0)) {
                place(there.x, there.y, px, py);
                edge(px, py, 9);
                const float mark[] = {px, py - 9, px + 7, py, px, py + 9, px - 7, py};
                hud::poly(mark, 4, 0xC77DFFFF);
            }
        }
        if (s.firstThere) {
            place(s.firstAt.x, s.firstAt.y, px, py);
            edge(px, py, 11);
            hud::disc(px, py, 8, 0x000000A0);
            hud::disc(px, py, 6.5f, hud::kBlue);
        }
    }
    // Le joueur 2, tourné comme il l'est, au-dessus de l'une ou l'autre carte.
    static void arrow(const HudState& s) {
        const float cx = kLeft + kRadarW / 2, cy = kBottom - kRadarH + kRadarH * 0.62f, c = std::cos(s.turned), n = std::sin(s.turned);
        const auto shape = [&](float k, uint32_t colour) {
            const float is[] = {0, -11, 8, 8, 0, 3.5f, -8, 8};
            float to[8];
            for (int i = 0; i < 4; i++) to[2 * i] = cx + k * (is[2 * i] * c + is[2 * i + 1] * n), to[2 * i + 1] = cy + k * (is[2 * i + 1] * c - is[2 * i] * n);
            hud::poly(to, 4, colour);
        };
        const float light = s.map ? s.mapLight : 1;
        shape(1.3f, uint32_t(0xB0 * light));
        shape(1, (hud::kWhite & 0xFFFFFF00) | uint32_t(0xFF * light));
    }
    static void bar(float x, float y, float w, float part, uint32_t c) {
        hud::rect(x - 2, y - 2, w + 4, 12, 0x0B0D13C8);
        hud::rect(x, y, w, 8, (c & 0xFFFFFF00) | 0x38);
        if (part > 0) hud::rect(x, y, w * std::min(part, 1.0f), 8, c);
    }
    // Comme celui du joueur 1 : un point blanc, une petite croix quand la balle touche.
    static void crosshair(const HudState& s) {
        const float x = 1280, y = 1080;
        hud::disc(x, y, 4.2f, 0x00000090);
        hud::disc(x, y, 2.7f, hud::kWhite);
        if (s.mark >= 0.25f) return;
        const uint32_t c = s.killed ? hud::kRed : hud::kWhite, light = uint32_t(255 * (1 - s.mark / 0.25f));
        for (int i = 0; i < 4; i++) {
            const float ax = i & 1 ? 1.0f : -1.0f, ay = i & 2 ? 1.0f : -1.0f;
            hud::line(x + ax * 5, y + ay * 5, x + ax * 13, y + ay * 13, 4.5f, light * 5 / 8);
            hud::line(x + ax * 6, y + ay * 6, x + ax * 12, y + ay * 12, 2.5f, (c & 0xFFFFFF00) | light);
        }
    }

    void draws(const HudState& s, double now) {
        if (s.radar) radar(s);
        if (s.radar || s.map) arrow(s);
        const float x = s.radar || s.map ? kLeft + kRadarW + 16 : kLeft;  // au bord quand il n'y a pas de carte
        bar(x, kBottom - 9, 132, s.health, s.health < 0.25f ? hud::kRed : hud::kGreen);
        if (s.armour > 0.005f) bar(x, kBottom - 26, 132, s.armour, hud::kBlue);

        // En haut à droite, comme pour le joueur 1 : l'arme et ses munitions, puis les étoiles. En bas à droite, la vitesse.
        const float right = 2560 - 32;
        float y = 720 + 20;
        if (s.weapons && s.weapon >= 0 && s.weapon < int(s.weapons->size())) {
            const HudWeapon& w = (*s.weapons)[size_t(s.weapon)];
            if (w.kind) {
                const hud::Picture& is = hud::picture(w.hash, now);
                if (is.corner >= 0) drawImage(is.corner, (right - 176) / hud::kW, y / hud::kH, 176 / hud::kW, 44 / hud::kH, 1);
                else if (is.corner == -2) {}
                else if (hud::within(is.wheel, right - 88, y - 2, 88, 48, 1)) {}
                else hud::narrow(w.name, right, y + 8, 24, hud::kWhite, 2, 420);
                y += 48;
            }
            char left[32];
            hud::ammo(w, left);
            if (left[0]) {
                hud::narrow(s.reloading ? T("Recharge", "Reloading") : left, right, y, 28, s.reloading ? hud::kSoft : !w.rounds ? hud::kRed : hud::kWhite, 2);
                y += 34;
            }
        }
        for (int i = 0; i < std::clamp(s.stars, 0, 6); i++) {
            hud::star(right - 12 - 30 * i, y + 16, 14.5f, 0x000000A0);
            hud::star(right - 12 - 30 * i, y + 16, 12, hud::kWhite);
        }
        if (s.inCar) {
            char speed[24];
            std::snprintf(speed, sizeof(speed), "%d", int(std::fabs(s.speed) * 3.6f + 0.5f));
            hud::text("km/h", right, kBottom - 33, 18, hud::kSoft, 2);
            hud::text(speed, right - 46, kBottom - 50, 38, hud::kWhite, 2);
        }
        if (s.aiming) crosshair(s);
    }
};

// La roue du jeu : huit cases en cercle, chacune pour un genre d'armes ; plusieurs armes du même genre se partagent une case.
struct Wheel {
    static constexpr float kX = 1280, kY = 1080, kAcross = 246, kDown = 232, kTileW = 164, kTileH = 103;
    static constexpr double kTap = 0.2;
    static constexpr int kSlots = 8;
    bool open = false;
    int slot = 0, in[kSlots]{}, seen = -1, before = -1;
    double since = 0;
    // Rester sur B dans la roue : l'arme choisie est lâchée par terre, comme le joueur 1.
    static constexpr double kLet = 0.6;
    int let = -1, letSlot = -1;
    double letSince = 0;
    float letPart = 0;
    bool letDone = false, spent = false;

    // En haut et à côté, les armes de poing ; à droite, les poings ; à gauche, l'arme d'épaule ; dessous, la mêlée ; le reste à lancer.
    static std::array<std::vector<int>, kSlots> sorted(const std::vector<HudWeapon>& all) {
        std::array<std::vector<int>, kSlots> to;
        static constexpr int kPlaces[5][2] = {{2, 2}, {5, 5}, {0, 1}, {6, 4}, {7, 3}};
        int many[5]{};
        for (size_t i = 0; i < all.size(); i++) {
            const int k = std::clamp(all[i].kind, 0, 4);
            to[size_t(kPlaces[k][many[k]++ % 2])].push_back(int(i));
        }
        return to;
    }

    // L'arme prise au relâchement, sinon -1. Un appui bref revient à l'arme d'avant (la suivante, s'il n'y en a pas eu).
    int picks(const std::vector<HudWeapon>& all, int current, bool held, const Pad& pad, double now) {
        const int n = int(all.size());
        if (current != seen) before = seen, seen = current;
        let = -1;
        if (held && n) {
            if (!since) since = now;
            const auto tiles = sorted(all);
            if (!open && now - since >= kTap) {
                open = true;
                spent = false, letDone = (pad.buttons & kB) != 0, letSince = 0, letPart = 0;
                for (int s = 0; s < kSlots; s++) {
                    in[s] = 0;
                    for (size_t i = 0; i < tiles[size_t(s)].size(); i++)
                        if (tiles[size_t(s)][i] == current) slot = s, in[s] = int(i);
                }
            }
            if (open) {
                if (std::hypot(pad.rx, pad.ry) > 0.5f) {
                    constexpr float part = hud::kTurn / kSlots;
                    const float a = std::atan2(pad.rx, pad.ry);
                    // (Il faut dépasser un peu le bord d'une case pour en changer : elle ne saute pas de l'une à l'autre.)
                    if (std::fabs(wrap(a - slot * part)) > part * 0.58f) slot = int(std::floor((a < 0 ? a + hud::kTurn : a) / part + 0.5f)) % kSlots;
                }
                if (const int many = int(tiles[size_t(slot)].size()); many > 1) {
                    if (pad.pressed & kRight) in[slot] = (in[slot] + 1) % many;
                    if (pad.pressed & kLeft) in[slot] = (in[slot] + many - 1) % many;
                    if (pad.pressed & (kLeft | kRight)) letSince = 0, spent = false;
                }
                const std::vector<int>& his = tiles[size_t(slot)];
                const int mine = his.empty() ? -1 : his[size_t(std::clamp(in[slot], 0, int(his.size()) - 1))];
                if (slot != letSlot) letSlot = slot, letSince = 0, spent = false;
                if (!(pad.buttons & kB)) letDone = false;
                if ((pad.buttons & kB) && !letDone && mine >= 0 && all[size_t(mine)].kind > 0) {
                    if (!letSince) letSince = now;
                    letPart = float(std::min(1.0, (now - letSince) / kLet));
                    if (letPart >= 1) let = mine, letDone = spent = true, letSince = 0, letPart = 0;
                } else letSince = 0, letPart = 0;
            }
            return -1;
        }
        const bool was = open, tapped = since && !open;
        open = false;
        since = 0;
        if (!n) return -1;
        if (was) {
            if (spent) return -1;  // il vient de lâcher celle-là : rien d'autre à prendre
            const auto tiles = sorted(all);
            const std::vector<int>& his = tiles[size_t(slot)];
            return his.empty() ? -1 : his[size_t(std::clamp(in[slot], 0, int(his.size()) - 1))];
        }
        if (!tapped) return -1;
        return before >= 0 && before < n && before != current ? before : (std::max(current, 0) + 1) % n;
    }

    void draws(const std::vector<HudWeapon>& all, double now) {
        if (!open || all.empty()) return;
        drawBlur(0, 0.5f, 1, 0.5f, 0.012f, 0x00000070);
        const auto tiles = sorted(all);
        constexpr float part = hud::kTurn / kSlots;
        // Le fil qui relie les cases.
        for (int i = 0; i < 64; i++) {
            const float a = i * hud::kTurn / 64, b = (i + 1) * hud::kTurn / 64;
            const auto hidden = [&](float t) {
                for (int s = 0; s < kSlots; s++)
                    if (std::fabs(kAcross * (std::sin(t) - std::sin(s * part))) < kTileW / 2 && std::fabs(kDown * (std::cos(t) - std::cos(s * part))) < kTileH / 2) return true;
                return false;
            };
            if (!hidden((a + b) / 2)) hud::line(kX + kAcross * std::sin(a), kY - kDown * std::cos(a), kX + kAcross * std::sin(b), kY - kDown * std::cos(b), 1.5f, 0xFFFFFF38);
        }
        static constexpr uint32_t kGlow[kSlots] = {0xE8B23A00, 0x2FD3C000, 0xFFFFFF00, 0x9A7BFF00, 0x62B4F000, 0xFF5FA200, 0x62B4F000, 0x7FD48C00};
        for (int s = 0; s < kSlots; s++) {
            const std::vector<int>& his = tiles[size_t(s)];
            const bool on = s == slot;
            const float x = kX + kAcross * std::sin(s * part) - kTileW / 2, y = kY - kDown * std::cos(s * part) - kTileH / 2;
            hud::rect(x, y, kTileW, kTileH, on ? 0xFFFFFF4C : 0x20222A9C);
            if (!his.empty()) {
                const HudWeapon& w = all[size_t(his[size_t(std::clamp(in[s], 0, int(his.size()) - 1))])];
                char left[32];
                hud::ammo(w, left);
                const float room = left[0] ? kTileH - 26 : kTileH;
                if (w.kind) drawGradient(x / hud::kW, (y + room - 26) / hud::kH, kTileW / hud::kW, 26 / hud::kH, kGlow[s], kGlow[s] | (on ? 0xB0 : 0x70), 0, 0, 0);
                if (!hud::within(hud::picture(w.hash, now).wheel, x + 12, y + 5, kTileW - 24, room - 10, on ? 1.0f : 0.85f))
                    hud::narrow(w.name, x + kTileW / 2, y + room / 2 - 12, 22, hud::kWhite, 1, kTileW - 16);
                if (left[0]) {
                    hud::rect(x, y + room, kTileW, 26, 0x171922D8);
                    hud::narrow(left, x + kTileW / 2, y + room + 2, 21, w.rounds || w.spare > 0 ? hud::kWhite : hud::kRed, 1, kTileW - 12);
                }
                if (his.size() > 1)  // un point par arme dans la case
                    for (size_t i = 0; i < his.size() && i < 9; i++) hud::disc(x + kTileW - 9 - 10 * float(std::min(his.size(), size_t(9)) - 1 - i), y + 9, 3, int(i) == in[s] ? hud::kWhite : 0xFFFFFF60);
            }
            const uint32_t edge = on ? 0xFFFFFFFF : 0xFFFFFF30;
            const float t = on ? 3.0f : 1.5f;
            hud::rect(x - t, y - t, kTileW + 2 * t, t, edge), hud::rect(x - t, y + kTileH, kTileW + 2 * t, t, edge);
            hud::rect(x - t, y, t, kTileH, edge), hud::rect(x + kTileW, y, t, kTileH, edge);
        }
        const std::vector<int>& his = tiles[size_t(slot)];
        static constexpr int kKinds[kSlots] = {2, 2, 0, 4, 3, 1, 3, 4};
        char name[96];
        hud::upper(his.empty() ? T("Vide", "Empty") : all[size_t(his[size_t(std::clamp(in[slot], 0, int(his.size()) - 1))])].name, name);
        hud::narrow(name, kX, kY - 26, 32, hud::kWhite, 1, 300);
        hud::narrow(kinds()[kKinds[slot]], kX, kY + 10, 23, 0xC4C7D0FF, 1, 300);
        if (!his.empty() && all[size_t(his[size_t(std::clamp(in[slot], 0, int(his.size()) - 1))])].kind > 0) {
            hud::narrow(T("RESTER SUR B : LÂCHER", "HOLD B: DROP"), kX, kY + 68, 17, 0xC4C7D0FF, 1, 300);
            if (letPart > 0) hud::rect(kX - 70, kY + 94, 140, 4, 0xFFFFFF38), hud::rect(kX - 70, kY + 94, 140 * letPart, 4, hud::kWhite);
        }
        if (his.size() > 1) hud::narrow(T("CROIX GAUCHE / DROITE : LA SUIVANTE", "D-PAD LEFT / RIGHT: NEXT"), kX, kY + 44, 17, 0xC4C7D0FF, 1, 300);
    }

    static const char* const* kinds() {
        static const char* const names[] = {T("MAINS NUES", "UNARMED"), T("CORPS À CORPS", "MELEE"), T("ARME DE POING", "HANDGUN"), T("ARME D'ÉPAULE", "LONG GUN"), T("À LANCER", "THROWN")};
        return names;
    }
};
