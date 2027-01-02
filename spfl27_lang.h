/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 PS5 — Multi-Language UI Table (Auto + 8 Languages) & Arabic RTL Shaper */
#ifndef SPFL27_LANG_H
#define SPFL27_LANG_H

#include <stdint.h>
#include <string.h>

enum {
    SPFL_LANG_AUTO = 0,
    SPFL_LANG_EN   = 1,
    SPFL_LANG_AR   = 2,
    SPFL_LANG_FR   = 3,
    SPFL_LANG_ES   = 4,
    SPFL_LANG_PT   = 5,
    SPFL_LANG_TR   = 6,
    SPFL_LANG_IT   = 7,
    SPFL_LANG_DE   = 8,
    SPFL_LANG_COUNT = 9
};

static const char *const g_spfl_lang_names[SPFL_LANG_COUNT] = {
    "Auto (PS5)",
    "English",
    "العربية",
    "Français",
    "Español",
    "Português",
    "Türkçe",
    "Italiano",
    "Deutsch"
};

typedef struct SpflLang {
    const char *play_fl27;
    const char *play_pes21;
    const char *settings;
    const char *not_installed;
    const char *rescan;
    const char *exit_lbl;
    const char *on_lbl;
    const char *off_lbl;

    /* Settings Tabs */
    const char *tab_display;
    const char *tab_online;
    const char *tab_mods;
    const char *tab_system;
    const char *tab_about;

    /* Display & GFX Rows */
    const char *row_lang;
    const char *row_preset;
    const char *row_res;
    const char *row_fg;
    const char *row_ingame_fps;
    const char *row_replay_fps;
    const char *row_hdr;
    const char *row_vsync;
    const char *row_hud;
    const char *row_af16;
    const char *row_shader;
    const char *row_bgm;
    const char *row_triggers;
    const char *row_match_fx;
    const char *row_night;
    const char *row_quick;

    /* Online & Sider Rows */
    const char *row_online;
    const char *row_udp;
    const char *row_voice;
    const char *row_voice_out;
    const char *row_voice_vol;
    const char *row_sider;
    const char *row_overlay;
    const char *row_stadiums;
    const char *row_scoreboards;
    const char *row_kits;
    const char *row_camera;
    const char *row_cam_preset;
    const char *row_weather;

    /* Switcher & Common Footer Hints */
    const char *hint_select;
    const char *hint_apply;
    const char *hint_apply_exit;
    const char *hint_back;
} SpflLang;

static const SpflLang g_spfl_langs[8] = {
    /* 0: English */
    {
        "PLAY FL 27", "PLAY PES 2021", "SETTINGS", "Not Installed  •  Connect USB",
        "Rescan", "Exit", "ON", "OFF",
        "DISPLAY & GFX", "ONLINE & SIDER", "MODS & PATCHES", "SAVES & SYSTEM", "ABOUT",
        "Interface Language", "Quick Graphics Preset", "Resolution", "120 FPS Frame Generation",
        "In-Game Frame Rate", "Replays & Demo Frame Rate", "HDR Output", "VSync",
        "FPS & Ping HUD", "Anisotropic Filtering", "RADV Shader Cache", "Music",
        "DualSense Adaptive Triggers", "DualSense Match FX", "DualSense Night Mode", "Quick Launch (Skip Menu)",
        "Online Mode", "Online UDP Port (P2P)", "Voice Chat", "Voice Output", "Voice Volume",
        "Built-in Sider Loader", "Sider Overlay Menu", "Sider: Stadium Server", "Sider: Scoreboards",
        "Sider: Kits & Badges", "Sider: Camera Mod", "Pro Camera Preset", "Sider: Weather & Nets",
        "Select / Change", "Apply Now", "Apply & Exit", "Back"
    },
    /* 1: Arabic */
    {
        "تشغيل FL 27", "تشغيل PES 2021", "الإعدادات", "غير مثبّتة  •  وصّل USB",
        "فحص", "خروج", "تشغيل", "إيقاف",
        "العرض والرسوم", "أونلاين و Sider", "المودات", "الحفظ والنظام", "حول",
        "لغة الواجهة", "إعدادات رسوم جاهزة", "دقة العرض", "توليد 120 فريم",
        "فريمات اللعب", "فريمات الإعادة", "إخراج HDR", "المزامنة VSync",
        "عداد FPS و Ping", "تنعيم الأرضية AF", "ذاكرة الشيدر RADV", "موسيقى القائمة",
        "أزرار DualSense التكيفية", "تأثيرات DualSense", "الوضع الليلي لليد", "تشغيل سريع (تخطي القائمة)",
        "وضع الأونلاين", "منفذ UDP (P2P)", "المحادثة الصوتية", "مخرج الصوت", "مستوى الصوت",
        "مشغّل Sider المدمج", "قائمة Sider داخل اللعبة", "سيرفر الملاعب", "لوحات النتائج",
        "الأطقم والشارات", "مود الكاميرا", "زاوية الكاميرا", "الطقس والشباك",
        "اختيار / تغيير", "تطبيق الآن", "تطبيق وخروج", "رجوع"
    },
    /* 2: French */
    {
        "JOUER FL 27", "JOUER PES 2021", "PARAMÈTRES", "Non installé  •  Brancher USB",
        "Scanner", "Quitter", "OUI", "NON",
        "AFFICHAGE", "EN LIGNE & SIDER", "MODS & PATCHS", "SYSTÈME", "À PROPOS",
        "Langue de l'interface", "Préréglage Graphique", "Résolution", "Génération 120 FPS",
        "FPS en Match", "FPS Ralenti & Démo", "Sortie HDR", "VSync",
        "Compteur FPS & Ping", "Filtrage Anisotrope", "Cache Shader RADV", "Musique",
        "Gâchettes DualSense", "Effets Match DualSense", "Mode Nuit DualSense", "Lancement Rapide",
        "Mode En Ligne", "Port UDP (P2P)", "Chat Vocal", "Sortie Vocale", "Volume Vocal",
        "Sider Intégré", "Menu Overlay Sider", "Serveur de Stades", "Tableaux de Score",
        "Maillots & Badges", "Mod Caméra", "Préréglage Caméra", "Météo & Filets",
        "Choisir / Modifier", "Appliquer", "Appliquer & Quitter", "Retour"
    },
    /* 3: Spanish */
    {
        "JUGAR FL 27", "JUGAR PES 2021", "AJUSTES", "No instalado  •  Conectar USB",
        "Escanear", "Salir", "SÍ", "NO",
        "PANTALLA Y GFX", "ONLINE Y SIDER", "MODS Y PARCHES", "SISTEMA", "ACERCA DE",
        "Idioma de Interfaz", "Preajuste Gráfico", "Resolución", "Generación 120 FPS",
        "FPS en Partido", "FPS Repeticiones", "Salida HDR", "VSync",
        "HUD FPS y Ping", "Filtro Anisotrópico", "Caché Shader RADV", "Música",
        "Gatillos DualSense", "Efectos DualSense", "Modo Noche DualSense", "Inicio Rápido",
        "Modo Online", "Puerto UDP (P2P)", "Chat de Voz", "Salida de Voz", "Volumen de Voz",
        "Sider Integrado", "Menú Overlay Sider", "Servidor de Estadios", "Marcadores",
        "Equipaciones y Parches", "Mod de Cámara", "Preajuste de Cámara", "Clima y Redes",
        "Seleccionar / Cambiar", "Aplicar Ahora", "Aplicar y Salir", "Volver"
    },
    /* 4: Portuguese */
    {
        "JOGAR FL 27", "JOGAR PES 2021", "CONFIGURAÇÕES", "Não instalado  •  Conecte USB",
        "Verificar", "Sair", "SIM", "NÃO",
        "TELA E GRÁFICOS", "ONLINE E SIDER", "MODS E PATCHES", "SISTEMA", "SOBRE",
        "Idioma da Interface", "Predefinição Gráfica", "Resolução", "Geração 120 FPS",
        "FPS em Jogo", "FPS Replays", "Saída HDR", "VSync",
        "HUD FPS e Ping", "Filtro Anisotrópico", "Cache Shader RADV", "Música",
        "Gatilhos DualSense", "Efeitos DualSense", "Modo Noturno DualSense", "Início Rápido",
        "Modo Online", "Porta UDP (P2P)", "Chat de Voz", "Saída de Voz", "Volume de Voz",
        "Sider Integrado", "Menu Overlay Sider", "Servidor de Estádios", "Placares",
        "Uniformes e Emblemas", "Mod de Câmera", "Predefinição Câmera", "Clima e Redes",
        "Selecionar / Alterar", "Aplicar Agora", "Aplicar e Sair", "Voltar"
    },
    /* 5: Turkish */
    {
        "FL 27 OYNA", "PES 2021 OYNA", "AYARLAR", "Kurulu Değil  •  USB Bağla",
        "Tara", "Çıkış", "AÇIK", "KAPALI",
        "EKRAN VE GRAFİK", "ONLİNE VE SİDER", "MODLAR", "SİSTEM", "HAKKINDA",
        "Arayüz Dili", "Hızlı Grafik Ön Ayarı", "Çözünürlük", "120 FPS Kare Üretimi",
        "Maç İçi FPS", "Tekrar ve Demo FPS", "HDR Çıkışı", "VSync",
        "FPS ve Ping HUD", "Anizotropik Filtre", "RADV Shader Önbellek", "Müzik",
        "DualSense Tetikleri", "DualSense Maç Efekti", "DualSense Gece Modu", "Hızlı Başlatma",
        "Online Mod", "Online UDP Portu", "Sesli Sohbet", "Ses Çıkışı", "Ses Seviyesi",
        "Dahili Sider", "Sider Overlay Menüsü", "Stadyum Sunucusu", "Skor Tabelaları",
        "Formalar ve Rozetler", "Kamera Modu", "Kamera Ön Ayarı", "Hava ve Ağlar",
        "Seç / Değiştir", "Şimdi Uygula", "Uygula ve Çık", "Geri"
    },
    /* 6: Italian */
    {
        "GIOCA FL 27", "GIOCA PES 2021", "IMPOSTAZIONI", "Non installato  •  Collega USB",
        "Scansiona", "Esci", "SÌ", "NO",
        "VIDEO E GRAFICA", "ONLINE E SIDER", "MOD E PATCH", "SISTEMA", "INFO",
        "Lingua Interfaccia", "Preset Grafico", "Risoluzione", "Generazione 120 FPS",
        "FPS in Partita", "FPS Replay e Demo", "Uscita HDR", "VSync",
        "HUD FPS e Ping", "Filtro Anisotropico", "Cache Shader RADV", "Musica",
        "Grilletti DualSense", "Effetti DualSense", "Modalità Notte Pad", "Avvio Rapido",
        "Modalità Online", "Porta UDP (P2P)", "Chat Vocale", "Uscita Vocale", "Volume Voce",
        "Sider Integrato", "Menu Overlay Sider", "Server Stadi", "Tabelloni",
        "Divise e Stemmi", "Mod Telecamera", "Preset Telecamera", "Meteo e Reti",
        "Seleziona / Cambia", "Applica Ora", "Applica ed Esci", "Indietro"
    },
    /* 7: German */
    {
        "FL 27 SPIELEN", "PES 2021 SPIELEN", "EINSTELLUNGEN", "Nicht installiert  •  USB verbinden",
        "Scannen", "Beenden", "EIN", "AUS",
        "ANZEIGE & GFX", "ONLINE & SIDER", "MODS & PATCHES", "SYSTEM", "ÜBER",
        "Menüsprache", "Grafik-Voreinstellung", "Auflösung", "120 FPS Frame-Gen",
        "Spiel-Bildrate", "Wiederholung FPS", "HDR-Ausgabe", "VSync",
        "FPS & Ping HUD", "Anisotrope Filterung", "RADV Shader-Cache", "Musik",
        "DualSense Trigger", "DualSense Match-FX", "DualSense Nachtmodus", "Schnellstart",
        "Online-Modus", "Online UDP-Port", "Sprachchat", "Sprachausgabe", "Sprachlautstärke",
        "Integrierter Sider", "Sider Overlay-Menü", "Stadion-Server", "Anzeigetafeln",
        "Trikots & Abzeichen", "Kamera-Mod", "Kamera-Preset", "Wetter & Netze",
        "Wählen / Ändern", "Anwenden", "Anwenden & Zurück", "Zurück"
    }
};

static int spfl_resolve_lang_idx(int cfg_lang, int ps5_sys_lang)
{
    if (cfg_lang >= 1 && cfg_lang < SPFL_LANG_COUNT) return cfg_lang - 1;
    switch (ps5_sys_lang) {
    case 21: return 1; /* Arabic */
    case 2: case 22: return 2; /* French */
    case 3: case 20: return 3; /* Spanish */
    case 7: case 17: return 4; /* Portuguese */
    case 19: return 5; /* Turkish */
    case 5: return 6; /* Italian */
    case 4: return 7; /* German */
    default: return 0; /* English */
    }
}

static const SpflLang *spfl_lang_get(int cfg_lang, int ps5_sys_lang)
{
    return &g_spfl_langs[spfl_resolve_lang_idx(cfg_lang, ps5_sys_lang)];
}

/* ---- Arabic Contextual Shaping + Lam-Alef Ligatures + Visual RTL Reorder ---- */
static int spfl_is_arabic_cp(uint32_t cp)
{
    return (cp >= 0x0600 && cp <= 0x06FF) || (cp >= 0xFB50 && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF);
}

typedef struct { uint16_t cp, iso, fin, ini, med; } SpflArForm;
static const SpflArForm k_spfl_ar_forms[] = {
    {0x0621, 0xFE80, 0xFE80, 0,      0     },
    {0x0622, 0xFE81, 0xFE82, 0,      0     },
    {0x0623, 0xFE83, 0xFE84, 0,      0     },
    {0x0624, 0xFE85, 0xFE86, 0,      0     },
    {0x0625, 0xFE87, 0xFE88, 0,      0     },
    {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C},
    {0x0627, 0xFE8D, 0xFE8E, 0,      0     },
    {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92},
    {0x0629, 0xFE93, 0xFE94, 0,      0     },
    {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98},
    {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C},
    {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0},
    {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4},
    {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8},
    {0x062F, 0xFEA9, 0xFEAA, 0,      0     },
    {0x0630, 0xFEAB, 0xFEAC, 0,      0     },
    {0x0631, 0xFEAD, 0xFEAE, 0,      0     },
    {0x0632, 0xFEAF, 0xFEB0, 0,      0     },
    {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4},
    {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8},
    {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC},
    {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0},
    {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4},
    {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8},
    {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC},
    {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0},
    {0x0640, 0x0640, 0x0640, 0x0640, 0x0640},
    {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4},
    {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8},
    {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC},
    {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0},
    {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4},
    {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8},
    {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC},
    {0x0648, 0xFEED, 0xFEEE, 0,      0     },
    {0x0649, 0xFEEF, 0xFEF0, 0,      0     },
    {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4},
};

static const SpflArForm *spfl_find_ar(uint32_t cp)
{
    for (size_t i = 0; i < sizeof(k_spfl_ar_forms) / sizeof(k_spfl_ar_forms[0]); i++) {
        if (k_spfl_ar_forms[i].cp == cp) return &k_spfl_ar_forms[i];
    }
    return NULL;
}

static int spfl_is_ltr_tok(uint32_t cp)
{
    return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
           cp == '.' || cp == '/' || cp == '_' || cp == '-' || cp == ':' || cp == '%' || cp == '+';
}

static int spfl_shape_utf8_to_visual(const char *utf8, uint32_t *vis, int cap)
{
    uint32_t raw[256];
    int rn = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    while (*p && rn < 256) {
        uint32_t cp = 0;
        if (p[0] < 0x80) { cp = *p++; }
        else if ((p[0] & 0xE0) == 0xC0 && p[1]) {
            cp = ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
            p += 2;
        } else if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
            cp = ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            p += 3;
        } else if ((p[0] & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
            cp = ((uint32_t)(p[0] & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) |
                 ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
            p += 4;
        } else { p++; continue; }
        /* Strip Arabic harakat/tashkeel marks (0x064B..0x065F) for crisp rendering */
        if (cp >= 0x064B && cp <= 0x065F) continue;
        raw[rn++] = cp;
    }
    if (rn <= 0) return 0;

    int has_ar = 0;
    for (int i = 0; i < rn; i++) {
        if (spfl_is_arabic_cp(raw[i])) { has_ar = 1; break; }
    }
    if (!has_ar) {
        int c = rn < cap ? rn : cap;
        memcpy(vis, raw, (size_t)c * sizeof(uint32_t));
        return c;
    }

    uint32_t shaped[256];
    int sn = 0;
    for (int i = 0; i < rn && sn < 256; i++) {
        uint32_t cp = raw[i];
        if (cp == 0x0644 && i + 1 < rn) {
            uint32_t nxt = raw[i + 1];
            uint16_t lig_iso = 0, lig_fin = 0;
            if (nxt == 0x0622) { lig_iso = 0xFEF5; lig_fin = 0xFEF6; }
            else if (nxt == 0x0623) { lig_iso = 0xFEF7; lig_fin = 0xFEF8; }
            else if (nxt == 0x0625) { lig_iso = 0xFEF9; lig_fin = 0xFEFA; }
            else if (nxt == 0x0627) { lig_iso = 0xFEFB; lig_fin = 0xFEFC; }
            if (lig_iso) {
                const SpflArForm *pf = (i > 0) ? spfl_find_ar(raw[i - 1]) : NULL;
                shaped[sn++] = (pf && pf->ini) ? lig_fin : lig_iso;
                i++;
                continue;
            }
        }
        const SpflArForm *f = spfl_find_ar(cp);
        if (!f) {
            if (cp == '(') cp = ')';
            else if (cp == ')') cp = '(';
            shaped[sn++] = cp;
            continue;
        }
        const SpflArForm *pf = (i > 0) ? spfl_find_ar(raw[i - 1]) : NULL;
        const SpflArForm *nf = (i + 1 < rn) ? spfl_find_ar(raw[i + 1]) : NULL;
        int conn_prev = (pf && pf->ini != 0);
        int conn_next = (nf != NULL && f->ini != 0);
        if (conn_prev && conn_next && f->med) shaped[sn++] = f->med;
        else if (conn_prev && f->fin) shaped[sn++] = f->fin;
        else if (conn_next && f->ini) shaped[sn++] = f->ini;
        else shaped[sn++] = f->iso;
    }

    int out_n = sn < cap ? sn : cap;
    for (int i = 0; i < out_n; i++) vis[i] = shaped[sn - 1 - i];

    /* Keep embedded LTR words/numbers (FL 27, PES 2021, USB, 120 FPS, HDR) in LTR order */
    int i = 0;
    while (i < out_n) {
        if (spfl_is_ltr_tok(vis[i])) {
            int start = i;
            int end = i;
            while (i < out_n && (spfl_is_ltr_tok(vis[i]) || vis[i] == ' ')) {
                if (spfl_is_ltr_tok(vis[i])) end = i;
                i++;
            }
            for (int l = start, r = end; l < r; l++, r--) {
                uint32_t tmp = vis[l]; vis[l] = vis[r]; vis[r] = tmp;
            }
        } else {
            i++;
        }
    }
    return out_n;
}

#endif /* SPFL27_LANG_H */
