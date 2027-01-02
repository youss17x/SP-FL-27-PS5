/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 PS5 — Full 8-Language UI Table (Auto + EN/AR/FR/ES/PT/TR/IT/DE) & Arabic RTL Shaper */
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
    /* Home & Common */
    const char *play_fl27;
    const char *play_pes21;
    const char *settings;
    const char *not_installed;
    const char *rescan;
    const char *exit_lbl;
    const char *on_lbl;
    const char *off_lbl;
    const char *btn_run;
    const char *btn_open;
    const char *val_default;
    const char *val_off_fast;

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

    /* Mods & Patches Tab */
    const char *sec_usb_inst;
    const char *sec_mod_tools;
    const char *mod_patches;
    const char *mod_optfile;
    const char *mod_manager;
    const char *mod_dpfile;
    const char *mod_stadium_chk;
    const char *mod_conflict;
    const char *mod_switcher;

    /* Saves & System Tab */
    const char *sec_savedata;
    const char *sec_storage;
    const char *sys_snapshots;
    const char *sys_bridge;
    const char *sys_backup;
    const char *sys_restore;
    const char *sys_copy_ssd;
    const char *sys_clear_cache;
    const char *sys_ping_test;
    const char *sys_voice_test;

    /* About Tab */
    const char *about_issues;
    const char *about_kofi;
    const char *about_scan;
    const char *about_select_qr;
    const char *about_report_row;
    const char *about_support_row;

    /* FL27 Switcher & Sider Mod Manager */
    const char *sw_gp;
    const char *sw_theme;
    const char *sw_lut;
    const char *sw_ctrl;
    const char *sw_classics;
    const char *sw_lockdown;
    const char *sw_replay;
    const char *sw_bgm;
    const char *sw_edit;
    const char *sw_keep_cur;
    const char *sw_restore_v120;
    const char *sw_ready;
    const char *sider_mgr_title;

    /* Footer Hints */
    const char *hint_switch_tab;
    const char *hint_nav;
    const char *hint_select;
    const char *hint_save_back;
    const char *hint_apply;
    const char *hint_apply_exit;
    const char *hint_back;
    const char *hint_browse;
    const char *hint_page;
    const char *hint_toggle;
    const char *hint_done;

    /* Remaining Values, Home & About Details */
    const char *val_custom;
    const char *val_auto;
    const char *val_all_matches;
    const char *val_friendly_only;
    const char *val_ds_speaker;
    const char *val_headset;
    const char *val_tv_audio;
    const char *val_on_default;
    const char *val_auto_clear;
    const char *val_full_fx;
    const char *val_light_bar;
    const char *val_unlocked;
    const char *val_stock;
    const char *home_kickoff_sider;
    const char *home_kickoff_fast;
    const char *msg_settings_saved;
    const char *sw_hdr_clean;
    const char *sw_hdr_dirty;
    const char *about_bugs_hdr;
    const char *about_bugs_l1;
    const char *about_bugs_l2;
    const char *about_bugs_f1;
    const char *about_bugs_f2;
    const char *about_sup_hdr;
    const char *about_sup_l1;
    const char *about_sup_l2;
    const char *about_sup_f1;
    const char *about_sup_f2;
    const char *about_qr_hint1;
    const char *about_qr_hint2;
    /* Save Snapshots Modal */
    const char *snap_title;
    const char *snap_slot;
    const char *snap_saved;
    const char *snap_empty;
    const char *snap_choose;
    const char *snap_save;
    const char *snap_restore;
    /* Final 100% Audit Polish */
    const char *val_light;
    const char *val_strong;
    const char *val_dim_quiet;
    const char *val_hold_l1;
    const char *val_install_addons;
    const char *prog_working;
    const char *prog_applying_sw;
    const char *home_not_found_usb;
} SpflLang;

static const SpflLang g_spfl_langs[8] = {
    /* 0: English */
    {
        "PLAY FL 27", "PLAY PES 2021", "SETTINGS", "Not Installed  •  Connect USB",
        "Rescan", "Exit", "ON", "OFF", "Run", "Open", "Default", "OFF (Fast Boot)",
        "DISPLAY & GFX", "ONLINE & SIDER", "MODS & PATCHES", "SAVES & SYSTEM", "ABOUT",
        "Interface Language", "Quick Graphics Preset", "Resolution", "120 FPS Frame Generation",
        "In-Game Frame Rate", "Replays & Demo Frame Rate", "HDR Output", "VSync",
        "FPS & Ping HUD", "Anisotropic Filtering", "RADV Shader Cache", "Music",
        "DualSense Adaptive Triggers", "DualSense Match FX", "DualSense Night Mode", "Quick Launch (Skip Menu)",
        "Online Mode", "Online UDP Port (P2P)", "Voice Chat", "Voice Output", "Voice Volume",
        "Built-in Sider Loader", "Sider Overlay Menu", "Sider: Stadium Server", "Sider: Scoreboards",
        "Sider: Kits & Badges", "Sider: Camera Mod", "Pro Camera Preset", "Sider: Weather & Nets",
        "USB INSTALLERS", "MODS & GAMEPLAY TOOLS",
        "Install Patches / WEPES / Sider (USB)", "Quick Install Option File (USB: EDIT00000000)",
        "Sider Mod Manager (Browse & Toggle CPK / Lua)", "Auto DpFileList.bin Generator (download/*.cpk)",
        "Stadium Server Health Checker (Verify Paths)", "Mod Conflict & Sider Log Checker",
        "FL27 Switcher (Gameplay / Theme / LUT / BGM)",
        "SAVE DATA", "STORAGE & DIAGNOSTICS",
        "Quick Save Snapshots (3 SSD Slots • No USB)", "Career & Save Web Bridge (LAN :8027)",
        "Backup Saves to USB", "Restore Saves from USB",
        "Copy Game from USB to SSD (Faster Boot)", "Clear Shader Cache (RADV / DXVK / VKD3D)",
        "Online Server & Ping Test", "Test Microphone (DualSense / Headset)",
        "GITHUB ISSUES", "SUPPORT ON KO-FI", "Scan with your phone camera",
        "SELECT QR CODE", "Report Issues on GitHub", "Support the Developer (Ko-fi)",
        "Gameplay Engine (Data/dt18_all.cpk)", "Menu & Scoreboard Theme Color",
        "Render Lighting Profile (LUT)", "Controller Button Icons (HUD)",
        "Classic Teams & Legends", "Lockdown Mode (Empty Stadiums)",
        "Replay Cutscenes (Goals / Highlights)", "Background Music (BGM Pack)",
        "Official Database (Stock EDIT00000000)",
        "Keep Current", "Restore v1.20", "Ready — choose any options below and press Apply.",
        "SIDER MOD MANAGER",
        "Switch Tab", "Navigate", "Select / Change", "Save & Back", "Apply Now", "Apply & Exit", "Back",
        "Browse", "Page", "Toggle ON / OFF", "Done",
        "Custom", "Auto", "All Online Matches", "Friendly Rooms Only",
        "DualSense Speaker", "Headset / PS5 Auto", "TV / Main Audio",
        "ON (Default)", "Auto-Clear on Boot", "Full (Light+Whistle+FX)", "Light Bar Only",
        "ON (Unlocked)", "OFF (Stock)",
        "Kick Off  •  Sider ON", "Kick Off  •  Fast Boot", "Settings saved",
        "FL27 SWITCHER  •  PS5 NATIVE", "FL27 SWITCHER  •  (* Unsaved Changes)",
        "Report Bugs & Port Issues",
        "Found a bug, crash, or mod/online problem in this PS5 port?",
        "Scan the QR code on the right to open GitHub Issues.",
        "Please include your PS5 firmware, game (FL 27 / PES 21),",
        "Sider / Online mode & steps to reproduce.",
        "Support Future PS5 Ports",
        "Enjoying Football Life 2027 & PES 2021 on PS5?",
        "Scan the QR code on the right to support updates & new ports.",
        "Every contribution helps keep PS5 ports free & maintained.",
        "Thank you for your support!",
        "1 / 2  •  UP / DOWN to switch", "2 / 2  •  UP / DOWN to switch",
        "INTERNAL SSD SAVE SNAPSHOTS", "Snapshot Slot", "Saved", "Empty",
        "Choose Slot", "Save Snapshot", "Restore Slot",
        "Light (Sprint)", "Strong (Pro)", "ON (Dim + Quiet)", "ON (Hold L1)",
        "Install via Add-ons", "Working...", "Applying FL27 Switcher...",
        "Game not found — connect USB & press Triangle"
    },
    /* 1: Arabic */
    {
        "تشغيل FL 27", "تشغيل PES 2021", "الإعدادات", "غير مثبّتة  •  وصّل USB",
        "فحص", "خروج", "تشغيل", "إيقاف", "تنفيذ", "فتح", "افتراضي", "إيقاف (تشغيل سريع)",
        "العرض والرسوم", "أونلاين و Sider", "المودات", "الحفظ والنظام", "حول",
        "لغة الواجهة", "إعدادات رسوم جاهزة", "دقة العرض", "توليد 120 فريم",
        "فريمات اللعب", "فريمات الإعادة", "إخراج HDR", "المزامنة VSync",
        "عداد FPS و Ping", "تنعيم الأرضية AF", "ذاكرة الشيدر RADV", "موسيقى القائمة",
        "أزرار DualSense التكيفية", "تأثيرات DualSense", "الوضع الليلي لليد", "تشغيل سريع (تخطي القائمة)",
        "وضع الأونلاين", "منفذ UDP (P2P)", "المحادثة الصوتية", "مخرج الصوت", "مستوى الصوت",
        "مشغّل Sider المدمج", "قائمة Sider داخل اللعبة", "سيرفر الملاعب", "لوحات النتائج",
        "الأطقم والشارات", "مود الكاميرا", "زاوية الكاميرا", "الطقس والشباك",
        "تثبيت من USB", "أدوات المودات واللعب",
        "تثبيت الباتشات و Sider من USB", "تثبيت أوبشن فايل سريع (EDIT00000000)",
        "مدير مودات Sider (تفعيل وتعطيل Lua / CPK)", "مولّد DpFileList.bin التلقائي",
        "فحص وربط سيرفر الملاعب", "فحص تعارضات المودات وسجل Sider",
        "مبدّل FL27 Switcher (اللعب / الثيم / الإضاءة / BGM)",
        "ملفات الحفظ", "التخزين والفحص",
        "نقاط حفظ سريعة على SSD (بدون USB)", "جسر الويب للـ Master League (:8027)",
        "نسخ احتياطي للتخزين إلى USB", "استعادة التخزين من USB",
        "نسخ اللعبة من USB إلى SSD (أسرع)", "مسح ذاكرة الشيدر (RADV / DXVK)",
        "اختبار سيرفر الأونلاين والـ Ping", "اختبار الميكروفون (DualSense / سماعة)",
        "مشاكل GitHub", "الدعم على Ko-fi", "امسح الرمز بكاميرا هاتفك",
        "اختر رمز QR", "الإبلاغ عن مشكلة في GitHub", "دعم المطور على Ko-fi",
        "محرك اللعب (dt18_all.cpk)", "لون الثيم ولوحة النتائج",
        "إضاءة الملعب (LUT)", "أيقونات أزرار اليد (HUD)",
        "الفرق الكلاسيكية والأساطير", "وضع الإغلاق (ملاعب فارغة)",
        "لقطات الإعادة والأهداف", "موسيقى الخلفية (حزمة BGM)",
        "قاعدة البيانات الأصلية (EDIT00000000)",
        "الإبقاء على الحالي", "استعادة v1.20", "جاهز — اختر الإعدادات المطلوبة ثم اضغط تطبيق الآن.",
        "مدير مودات Sider",
        "تبديل القسم", "تنقّل", "تغيير", "حفظ ورجوع", "تطبيق الآن", "تطبيق وخروج", "رجوع",
        "تصفّح", "صفحة", "تشغيل / إيقاف", "تم",
        "مخصّص", "تلقائي", "كل مباريات الأونلاين", "الغرف الودية فقط",
        "سماعة يد DualSense", "سماعة الرأس / تلقائي", "صوت التلفاز الرئيسي",
        "تشغيل (افتراضي)", "مسح تلقائي عند التشغيل", "كامل (إضاءة + صافرة + مؤثرات)", "شريط الإضاءة فقط",
        "تشغيل (مفتوحة)", "إيقاف (أصلية)",
        "انطلاق  •  Sider مفعل", "انطلاق  •  تشغيل سريع", "تم حفظ الإعدادات",
        "مبدّل FL27 Switcher  •  أصلي على PS5", "مبدّل FL27 Switcher  •  (* تغييرات غير محفوظة)",
        "الإبلاغ عن الأعطال ومشاكل البورت",
        "هل واجهت عطلاً أو مشكلة في المودات أو الأونلاين؟",
        "امسح رمز QR على اليمين لفتح صفحة GitHub Issues.",
        "يرجى ذكر إصدار PS5 واللعبة (FL 27 / PES 21)",
        "ووضع Sider / الأونلاين وخطوات تكرار المشكلة.",
        "ادعم بورتات PS5 القادمة",
        "هل تستمتع بـ Football Life 2027 على PS5؟",
        "امسح رمز QR على اليمين لدعم التحديثات والألعاب الجديدة.",
        "كل مساهمة تساعد في استمرار البورتات مجانية ومحدّثة.",
        "شكراً جزيلاً لدعمك!",
        "1 / 2  •  أعلى / أسفل للتبديل", "2 / 2  •  أعلى / أسفل للتبديل",
        "نقاط الحفظ السريعة على SSD", "خانة الحفظ", "محفوظ", "فارغ",
        "اختر خانة", "حفظ نقطة", "استعادة",
        "خفيف (جري)", "قوي (احترافي)", "تشغيل (خافت وهادئ)", "تشغيل (اضغط L1)",
        "ثبّتها من الإضافات", "جاري العمل...", "جاري تطبيق FL27 Switcher...",
        "اللعبة غير موجودة — وصّل USB واضغط مثلث"
    },
    /* 2: French */
    {
        "JOUER FL 27", "JOUER PES 2021", "PARAMÈTRES", "Non installé  •  Brancher USB",
        "Scanner", "Quitter", "OUI", "NON", "Lancer", "Ouvrir", "Par défaut", "NON (Démarrage rapide)",
        "AFFICHAGE", "EN LIGNE & SIDER", "MODS & PATCHS", "SYSTÈME", "À PROPOS",
        "Langue de l'interface", "Préréglage Graphique", "Résolution", "Génération 120 FPS",
        "FPS en Match", "FPS Ralenti & Démo", "Sortie HDR", "VSync",
        "Compteur FPS & Ping", "Filtrage Anisotrope", "Cache Shader RADV", "Musique",
        "Gâchettes DualSense", "Effets Match DualSense", "Mode Nuit DualSense", "Lancement Rapide",
        "Mode En Ligne", "Port UDP (P2P)", "Chat Vocal", "Sortie Vocale", "Volume Vocal",
        "Sider Intégré", "Menu Overlay Sider", "Serveur de Stades", "Tableaux de Score",
        "Maillots & Badges", "Mod Caméra", "Préréglage Caméra", "Météo & Filets",
        "INSTALLATEURS USB", "OUTILS MODS & GAMEPLAY",
        "Installer Patchs / WEPES / Sider (USB)", "Installer Option File (USB: EDIT00000000)",
        "Gestionnaire de Mods Sider (CPK / Lua)", "Générateur Auto DpFileList.bin",
        "Vérificateur Serveur de Stades", "Vérificateur Conflits & Logs Sider",
        "FL27 Switcher (Gameplay / Thème / LUT / BGM)",
        "SAUVEGARDES", "STOCKAGE & DIAGNOSTIC",
        "Sauvegardes Rapides SSD (3 emplacements)", "Pont Web Carrière & Saves (LAN :8027)",
        "Sauvegarder vers USB", "Restaurer depuis USB",
        "Copier le Jeu USB vers SSD (Plus rapide)", "Vider le Cache Shader (RADV / DXVK)",
        "Test Serveur En Ligne & Ping", "Tester le Microphone (DualSense / Casque)",
        "ISSUES GITHUB", "SOUTENIR SUR KO-FI", "Scannez avec votre téléphone",
        "CHOISIR CODE QR", "Signaler un bug sur GitHub", "Soutenir le développeur (Ko-fi)",
        "Moteur Gameplay (dt18_all.cpk)", "Couleur Thème & Tableau",
        "Profil d'Éclairage (LUT)", "Icônes Manette (HUD)",
        "Équipes Classiques & Légendes", "Mode Huis Clos (Stades Vides)",
        "Ralentis & Cinématiques", "Musique de Fond (Pack BGM)",
        "Base Officielle (EDIT00000000)",
        "Garder l'actuel", "Restaurer v1.20", "Prêt — choisissez vos options puis cliquez sur Appliquer.",
        "GESTIONNAIRE SIDER",
        "Onglet", "Naviguer", "Modifier", "Sauvegarder", "Appliquer", "Appliquer & Quitter", "Retour",
        "Parcourir", "Page", "Activer / Désactiver", "Terminé",
        "Personnalisé", "Auto", "Tous les matchs en ligne", "Salles amicales",
        "Haut-parleur DualSense", "Casque / PS5 Auto", "TV / Audio principal",
        "OUI (Par défaut)", "Vider au démarrage", "Complet (Lumière+Sifflet+FX)", "Barre lumineuse seule",
        "OUI (Débloqué)", "NON (Origine)",
        "Coup d'envoi  •  Sider OUI", "Coup d'envoi  •  Rapide", "Paramètres enregistrés",
        "FL27 SWITCHER  •  PS5 NATIF", "FL27 SWITCHER  •  (* Modifications non sauvées)",
        "Signaler des bugs",
        "Vous avez trouvé un bug, un crash ou un souci Sider/Online ?",
        "Scannez le QR code à droite pour ouvrir GitHub Issues.",
        "Indiquez votre firmware PS5, le jeu (FL 27 / PES 21),",
        "le mode Sider / Online et les étapes du bug.",
        "Soutenir les futurs ports PS5",
        "Vous aimez Football Life 2027 & PES 2021 sur PS5 ?",
        "Scannez le QR code à droite pour soutenir le projet.",
        "Chaque contribution aide à garder ces ports gratuits.",
        "Merci pour votre soutien !",
        "1 / 2  •  HAUT / BAS pour changer", "2 / 2  •  HAUT / BAS pour changer",
        "SAUVEGARDES RAPIDES SSD", "Emplacement", "Sauvé", "Vide",
        "Choisir", "Sauvegarder", "Restaurer",
        "Léger (Sprint)", "Fort (Pro)", "OUI (Calme)", "OUI (Maintenir L1)",
        "Installer via Add-ons", "En cours...", "Application FL27 Switcher...",
        "Jeu introuvable — branchez l'USB et appuyez sur Triangle"
    },
    /* 3: Spanish */
    {
        "JUGAR FL 27", "JUGAR PES 2021", "AJUSTES", "No instalado  •  Conectar USB",
        "Escanear", "Salir", "SÍ", "NO", "Ejecutar", "Abrir", "Predeterminado", "NO (Inicio Rápido)",
        "PANTALLA Y GFX", "ONLINE Y SIDER", "MODS Y PARCHES", "SISTEMA", "ACERCA DE",
        "Idioma de Interfaz", "Preajuste Gráfico", "Resolución", "Generación 120 FPS",
        "FPS en Partido", "FPS Repeticiones", "Salida HDR", "VSync",
        "HUD FPS y Ping", "Filtro Anisotrópico", "Caché Shader RADV", "Música",
        "Gatillos DualSense", "Efectos DualSense", "Modo Noche DualSense", "Inicio Rápido",
        "Modo Online", "Puerto UDP (P2P)", "Chat de Voz", "Salida de Voz", "Volumen de Voz",
        "Sider Integrado", "Menú Overlay Sider", "Servidor de Estadios", "Marcadores",
        "Equipaciones y Parches", "Mod de Cámara", "Preajuste de Cámara", "Clima y Redes",
        "INSTALADORES USB", "HERRAMIENTAS DE MODS",
        "Instalar Parches / WEPES / Sider (USB)", "Instalar Option File (USB: EDIT00000000)",
        "Gestor de Mods Sider (CPK / Lua)", "Generador Auto DpFileList.bin",
        "Verificador Servidor de Estadios", "Comprobar Conflictos y Log Sider",
        "FL27 Switcher (Gameplay / Tema / LUT / BGM)",
        "PARTIDAS GUARDADAS", "ALMACENAMIENTO Y RED",
        "Guardado Rápido SSD (3 ranuras)", "Puente Web Carrera y Saves (LAN :8027)",
        "Respaldar Partidas a USB", "Restaurar Partidas desde USB",
        "Copiar Juego de USB a SSD (Más rápido)", "Limpiar Caché Shader (RADV / DXVK)",
        "Prueba de Servidor Online y Ping", "Probar Micrófono (DualSense / Auriculares)",
        "GITHUB ISSUES", "APOYAR EN KO-FI", "Escanea con la cámara del móvil",
        "SELECCIONAR QR", "Reportar errores en GitHub", "Apoyar al desarrollador (Ko-fi)",
        "Motor de Juego (dt18_all.cpk)", "Color de Tema y Marcador",
        "Perfil de Iluminación (LUT)", "Iconos de Mando (HUD)",
        "Equipos Clásicos y Leyendas", "Modo Puerta Cerrada (Sin Público)",
        "Repeticiones de Goles", "Música de Fondo (Pack BGM)",
        "Base Oficial (EDIT00000000)",
        "Mantener actual", "Restaurar v1.20", "Listo — elige tus opciones y pulsa Aplicar Ahora.",
        "GESTOR DE MODS SIDER",
        "Pestaña", "Navegar", "Cambiar", "Guardar y Salir", "Aplicar Ahora", "Aplicar y Salir", "Volver",
        "Explorar", "Página", "Activar / Desactivar", "Listo",
        "Personalizado", "Auto", "Todos los partidos online", "Solo salas amistosas",
        "Altavoz DualSense", "Auriculares / PS5 Auto", "TV / Audio principal",
        "SÍ (Predeterminado)", "Limpiar al iniciar", "Completo (Luz+Silbato+FX)", "Solo barra de luz",
        "SÍ (Desbloqueado)", "NO (Original)",
        "Partido  •  Sider SÍ", "Partido  •  Inicio rápido", "Ajustes guardados",
        "FL27 SWITCHER  •  PS5 NATIVO", "FL27 SWITCHER  •  (* Cambios sin guardar)",
        "Reportar errores y problemas",
        "¿Encontraste un bug, crash o fallo de mods/online?",
        "Escanea el código QR a la derecha para abrir GitHub Issues.",
        "Incluye tu firmware PS5, juego (FL 27 / PES 21),",
        "modo Sider / Online y pasos para reproducirlo.",
        "Apoyar futuros ports de PS5",
        "¿Disfrutando de Football Life 2027 & PES 2021 en PS5?",
        "Escanea el código QR para apoyar actualizaciones y ports.",
        "Cada aporte ayuda a mantener estos ports gratuitos.",
        "¡Gracias por tu apoyo!",
        "1 / 2  •  ARRIBA / ABAJO para cambiar", "2 / 2  •  ARRIBA / ABAJO para cambiar",
        "GUARDADOS RÁPIDOS SSD", "Ranura", "Guardado", "Vacío",
        "Elegir", "Guardar", "Restaurar",
        "Suave (Sprint)", "Fuerte (Pro)", "SÍ (Silencioso)", "SÍ (Mantener L1)",
        "Instalar en Add-ons", "Trabajando...", "Aplicando FL27 Switcher...",
        "Juego no encontrado — conecta el USB y pulsa Triángulo"
    },
    /* 4: Portuguese */
    {
        "JOGAR FL 27", "JOGAR PES 2021", "CONFIGURAÇÕES", "Não instalado  •  Conecte USB",
        "Verificar", "Sair", "SIM", "NÃO", "Executar", "Abrir", "Padrão", "NÃO (Início Rápido)",
        "TELA E GRÁFICOS", "ONLINE E SIDER", "MODS E PATCHES", "SISTEMA", "SOBRE",
        "Idioma da Interface", "Predefinição Gráfica", "Resolução", "Geração 120 FPS",
        "FPS em Jogo", "FPS Replays", "Saída HDR", "VSync",
        "HUD FPS e Ping", "Filtro Anisotrópico", "Cache Shader RADV", "Música",
        "Gatilhos DualSense", "Efeitos DualSense", "Modo Noturno DualSense", "Início Rápido",
        "Modo Online", "Porta UDP (P2P)", "Chat de Voz", "Saída de Voz", "Volume de Voz",
        "Sider Integrado", "Menu Overlay Sider", "Servidor de Estádios", "Placares",
        "Uniformes e Emblemas", "Mod de Câmera", "Predefinição Câmera", "Clima e Redes",
        "INSTALADORES USB", "FERRAMENTAS DE MODS",
        "Instalar Patches / WEPES / Sider (USB)", "Instalar Option File (USB: EDIT00000000)",
        "Gerenciador de Mods Sider (CPK / Lua)", "Gerador Auto DpFileList.bin",
        "Verificador Servidor de Estádios", "Verificar Conflitos e Log Sider",
        "FL27 Switcher (Gameplay / Tema / LUT / BGM)",
        "DADOS SALVOS", "ARMAZENAMENTO E REDE",
        "Snapshots Rápidos SSD (3 slots)", "Ponte Web Carreira e Saves (LAN :8027)",
        "Backup de Saves para USB", "Restaurar Saves do USB",
        "Copiar Jogo do USB para SSD", "Limpar Cache Shader (RADV / DXVK)",
        "Teste de Servidor Online e Ping", "Testar Microfone (DualSense / Headset)",
        "GITHUB ISSUES", "APOIAR NO KO-FI", "Escaneie com a câmera do celular",
        "ESCOLHER QR CODE", "Reportar bugs no GitHub", "Apoiar o desenvolvedor (Ko-fi)",
        "Motor de Jogo (dt18_all.cpk)", "Cor do Tema e Placar",
        "Perfil de Iluminação (LUT)", "Ícones do Controle (HUD)",
        "Times Clássicos e Lendas", "Portões Fechados (Estádios Vazios)",
        "Replays e Melhores Momentos", "Música de Fundo (Pack BGM)",
        "Base Oficial (EDIT00000000)",
        "Manter atual", "Restaurar v1.20", "Pronto — escolha as opções abaixo e clique em Aplicar.",
        "GERENCIADOR SIDER",
        "Aba", "Navegar", "Alterar", "Salvar e Voltar", "Aplicar Agora", "Aplicar e Sair", "Voltar",
        "Navegar", "Página", "Ativar / Desativar", "Concluir",
        "Personalizado", "Auto", "Todas as partidas online", "Apenas salas amistosas",
        "Alto-falante DualSense", "Headset / PS5 Auto", "TV / Áudio principal",
        "SIM (Padrão)", "Limpar ao iniciar", "Completo (Luz+Apito+FX)", "Apenas barra de luz",
        "SIM (Desbloqueado)", "NÃO (Original)",
        "Jogar  •  Sider SIM", "Jogar  •  Início rápido", "Configurações salvas",
        "FL27 SWITCHER  •  PS5 NATIVO", "FL27 SWITCHER  •  (* Alterações não salvas)",
        "Reportar bugs e problemas",
        "Encontrou um bug, crash ou problema com mods/online?",
        "Escaneie o QR code à direita para abrir o GitHub Issues.",
        "Inclua seu firmware PS5, jogo (FL 27 / PES 21),",
        "modo Sider / Online e passos para reproduzir.",
        "Apoiar futuros ports de PS5",
        "Curtindo Football Life 2027 & PES 2021 no PS5?",
        "Escaneie o QR code à direita para apoiar novos ports.",
        "Cada contribuição ajuda a manter os ports gratuitos.",
        "Obrigado pelo seu apoio!",
        "1 / 2  •  CIMA / BAIXO para alternar", "2 / 2  •  CIMA / BAIXO para alternar",
        "SNAPSHOTS RÁPIDOS NO SSD", "Slot", "Salvo", "Vazio",
        "Escolher", "Salvar", "Restaurar",
        "Leve (Sprint)", "Forte (Pro)", "SIM (Silencioso)", "SIM (Segurar L1)",
        "Instalar em Add-ons", "Processando...", "Aplicando FL27 Switcher...",
        "Jogo não encontrado — conecte o USB e aperte Triângulo"
    },
    /* 5: Turkish */
    {
        "FL 27 OYNA", "PES 2021 OYNA", "AYARLAR", "Kurulu Değil  •  USB Bağla",
        "Tara", "Çıkış", "AÇIK", "KAPALI", "Çalıştır", "Aç", "Varsayılan", "KAPALI (Hızlı Açılış)",
        "EKRAN VE GRAFİK", "ONLİNE VE SİDER", "MODLAR", "SİSTEM", "HAKKINDA",
        "Arayüz Dili", "Hızlı Grafik Ön Ayarı", "Çözünürlük", "120 FPS Kare Üretimi",
        "Maç İçi FPS", "Tekrar ve Demo FPS", "HDR Çıkışı", "VSync",
        "FPS ve Ping HUD", "Anizotropik Filtre", "RADV Shader Önbellek", "Müzik",
        "DualSense Tetikleri", "DualSense Maç Efekti", "DualSense Gece Modu", "Hızlı Başlatma",
        "Online Mod", "Online UDP Portu", "Sesli Sohbet", "Ses Çıkışı", "Ses Seviyesi",
        "Dahili Sider", "Sider Overlay Menüsü", "Stadyum Sunucusu", "Skor Tabelaları",
        "Formalar ve Rozetler", "Kamera Modu", "Kamera Ön Ayarı", "Hava ve Ağlar",
        "USB YÜKLEYİCİLER", "MOD VE OYNANIŞ ARAÇLARI",
        "Yama / WEPES / Sider Yükle (USB)", "Option File Hızlı Yükle (USB)",
        "Sider Mod Yöneticisi (CPK / Lua)", "Otomatik DpFileList.bin Oluşturucu",
        "Stadyum Sunucusu Kontrolü", "Mod Çakışma ve Sider Log Kontrolü",
        "FL27 Switcher (Oynanış / Tema / LUT / BGM)",
        "KAYIT VERİLERİ", "DEPOLAMA VE TEST",
        "Hızlı SSD Kayıt Noktaları (3 Slot)", "Kariyer ve Kayıt Web Köprüsü (:8027)",
        "Kayıtları USB'ye Yedekle", "Kayıtları USB'den Geri Yükle",
        "Oyunu USB'den SSD'ye Kopyala", "Shader Önbelleğini Temizle",
        "Online Sunucu ve Ping Testi", "Mikrofon Testi (DualSense / Kulaklık)",
        "GITHUB SORUNLARI", "KO-FI DESTEK", "Telefon kamerasıyla tara",
        "QR KOD SEÇ", "GitHub'da Sorun Bildir", "Geliştiriciyi Destekle (Ko-fi)",
        "Oynanış Motoru (dt18_all.cpk)", "Menü ve Skor Tabelası Rengi",
        "Aydınlatma Profili (LUT)", "Kontrolcü Tuş Simgeleri (HUD)",
        "Klasik Takımlar ve Efsaneler", "Seyircisiz Mod (Boş Stadyumlar)",
        "Gol Tekrarları", "Arka Plan Müziği (BGM Paketi)",
        "Resmi Veritabanı (EDIT00000000)",
        "Mevcut Kalsın", "v1.20 Geri Yükle", "Hazır — seçenekleri seçin ve Şimdi Uygula'ya basın.",
        "SİDER MOD YÖNETİCİSİ",
        "Sekme", "Gezin", "Değiştir", "Kaydet ve Çık", "Şimdi Uygula", "Uygula ve Çık", "Geri",
        "Gezin", "Sayfa", "Aç / Kapat", "Tamam",
        "Özel", "Otomatik", "Tüm Online Maçlar", "Sadece Dostluk Odaları",
        "DualSense Hoparlörü", "Kulaklık / PS5 Oto", "TV / Ana Ses",
        "AÇIK (Varsayılan)", "Açılışta Temizle", "Tam (Işık+Düdük+Efekt)", "Sadece Işık Çubuğu",
        "AÇIK (Kilit Açık)", "KAPALI (Orijinal)",
        "Başla  •  Sider AÇIK", "Başla  •  Hızlı Açılış", "Ayarlar kaydedildi",
        "FL27 SWITCHER  •  PS5 YEREL", "FL27 SWITCHER  •  (* Kaydedilmemiş)",
        "Hata ve Sorun Bildir",
        "Bu PS5 portunda hata, çökme veya mod sorunu mu buldunuz?",
        "GitHub Issues açmak için sağdaki QR kodu tarayın.",
        "Lütfen PS5 sürümünüzü, oyunu (FL 27 / PES 21),",
        "Sider / Online modunu ve adımları ekleyin.",
        "Gelecek PS5 Portlarını Destekle",
        "PS5'te Football Life 2027 & PES 2021 keyfini çıkarıyor musunuz?",
        "Güncellemeleri desteklemek için sağdaki QR kodu tarayın.",
        "Her destek PS5 portlarının ücretsiz kalmasını sağlar.",
        "Desteğiniz için teşekkürler!",
        "1 / 2  •  YUKARI / AŞAĞI ile değiştir", "2 / 2  •  YUKARI / AŞAĞI ile değiştir",
        "DAHİLİ SSD KAYIT NOKTALARI", "Kayıt Slotu", "Kayıtlı", "Boş",
        "Slot Seç", "Kaydet", "Geri Yükle",
        "Hafif (Koşu)", "Güçlü (Pro)", "AÇIK (Sessiz)", "AÇIK (L1 Basılı)",
        "Add-ons'tan Yükle", "İşleniyor...", "FL27 Switcher Uygulanıyor...",
        "Oyun bulunamadı — USB bağlayın ve Üçgen'e basın"
    },
    /* 6: Italian */
    {
        "GIOCA FL 27", "GIOCA PES 2021", "IMPOSTAZIONI", "Non installato  •  Collega USB",
        "Scansiona", "Esci", "SÌ", "NO", "Avvia", "Apri", "Predefinito", "NO (Avvio Rapido)",
        "VIDEO E GRAFICA", "ONLINE E SIDER", "MOD E PATCH", "SISTEMA", "INFO",
        "Lingua Interfaccia", "Preset Grafico", "Risoluzione", "Generazione 120 FPS",
        "FPS in Partita", "FPS Replay e Demo", "Uscita HDR", "VSync",
        "HUD FPS e Ping", "Filtro Anisotropico", "Cache Shader RADV", "Musica",
        "Grilletti DualSense", "Effetti DualSense", "Modalità Notte Pad", "Avvio Rapido",
        "Modalità Online", "Porta UDP (P2P)", "Chat Vocale", "Uscita Vocale", "Volume Voce",
        "Sider Integrato", "Menu Overlay Sider", "Server Stadi", "Tabelloni",
        "Divise e Stemmi", "Mod Telecamera", "Preset Telecamera", "Meteo e Reti",
        "INSTALLAZIONE USB", "STRUMENTI MOD E GAMEPLAY",
        "Installa Patch / WEPES / Sider (USB)", "Installa Option File (USB: EDIT00000000)",
        "Gestore Mod Sider (CPK / Lua)", "Generatore Auto DpFileList.bin",
        "Verifica Server Stadi", "Controllo Conflitti e Log Sider",
        "FL27 Switcher (Gameplay / Tema / LUT / BGM)",
        "SALVATAGGI", "ARCHIVIAZIONE E RETE",
        "Salvataggi Rapidi SSD (3 Slot)", "Ponte Web Carriera e Save (LAN :8027)",
        "Backup Salvataggi su USB", "Ripristina Salvataggi da USB",
        "Copia Gioco da USB a SSD", "Pulisci Cache Shader (RADV / DXVK)",
        "Test Server Online e Ping", "Test Microfono (DualSense / Cuffie)",
        "GITHUB ISSUES", "SUPPORTA SU KO-FI", "Scansiona con lo smartphone",
        "SELEZIONA QR CODE", "Segnala bug su GitHub", "Supporta lo sviluppatore (Ko-fi)",
        "Motore Gameplay (dt18_all.cpk)", "Colore Tema e Tabellone",
        "Profilo Illuminazione (LUT)", "Icone Controller (HUD)",
        "Squadre Classiche e Leggende", "Porte Chiuse (Stadi Vuoti)",
        "Replay Gol e Azioni", "Musica di Sottofondo (Pack BGM)",
        "Database Ufficiale (EDIT00000000)",
        "Mantieni attuale", "Ripristina v1.20", "Pronto — scegli le opzioni e premi Applica Ora.",
        "GESTORE MOD SIDER",
        "Scheda", "Naviga", "Cambia", "Salva ed Esci", "Applica Ora", "Applica ed Esci", "Indietro",
        "Sfoglia", "Pagina", "Attiva / Disattiva", "Fatto",
        "Personalizzato", "Auto", "Tutte le partite online", "Solo stanze amichevoli",
        "Altoparlante DualSense", "Cuffie / PS5 Auto", "TV / Audio principale",
        "SÌ (Predefinito)", "Pulisci all'avvio", "Completo (Luce+Fischio+FX)", "Solo barra luminosa",
        "SÌ (Sbloccato)", "NO (Originale)",
        "Calcio d'inizio  •  Sider SÌ", "Calcio d'inizio  •  Rapido", "Impostazioni salvate",
        "FL27 SWITCHER  •  PS5 NATIVO", "FL27 SWITCHER  •  (* Non salvato)",
        "Segnala bug e problemi",
        "Hai trovato un bug, crash o problema con mod/online?",
        "Scansiona il QR code a destra per aprire GitHub Issues.",
        "Indica firmware PS5, gioco (FL 27 / PES 21),",
        "modalità Sider / Online e passaggi per riprodurlo.",
        "Supporta i futuri port PS5",
        "Ti piace Football Life 2027 & PES 2021 su PS5?",
        "Scansiona il QR code a destra per supportare nuovi port.",
        "Ogni contributo aiuta a mantenere i port gratuiti.",
        "Grazie per il tuo supporto!",
        "1 / 2  •  SU / GIÙ per cambiare", "2 / 2  •  SU / GIÙ per cambiare",
        "SALVATAGGI RAPIDI SSD", "Slot", "Salvato", "Vuoto",
        "Scegli Slot", "Salva", "Ripristina",
        "Leggero (Scatto)", "Forte (Pro)", "SÌ (Silenzioso)", "SÌ (Tieni L1)",
        "Installa da Add-ons", "Attendere...", "Applicazione FL27 Switcher...",
        "Gioco non trovato — collega USB e premi Triangolo"
    },
    /* 7: German */
    {
        "FL 27 SPIELEN", "PES 2021 SPIELEN", "EINSTELLUNGEN", "Nicht installiert  •  USB verbinden",
        "Scannen", "Beenden", "EIN", "AUS", "Starten", "Öffnen", "Standard", "AUS (Schnellstart)",
        "ANZEIGE & GFX", "ONLINE & SIDER", "MODS & PATCHES", "SYSTEM", "ÜBER",
        "Menüsprache", "Grafik-Voreinstellung", "Auflösung", "120 FPS Frame-Gen",
        "Spiel-Bildrate", "Wiederholung FPS", "HDR-Ausgabe", "VSync",
        "FPS & Ping HUD", "Anisotrope Filterung", "RADV Shader-Cache", "Musik",
        "DualSense Trigger", "DualSense Match-FX", "DualSense Nachtmodus", "Schnellstart",
        "Online-Modus", "Online UDP-Port", "Sprachchat", "Sprachausgabe", "Sprachlautstärke",
        "Integrierter Sider", "Sider Overlay-Menü", "Stadion-Server", "Anzeigetafeln",
        "Trikots & Abzeichen", "Kamera-Mod", "Kamera-Preset", "Wetter & Netze",
        "USB-INSTALLER", "MOD- & GAMEPLAY-TOOLS",
        "Patches / WEPES / Sider installieren (USB)", "Option File installieren (USB: EDIT00000000)",
        "Sider Mod-Manager (CPK / Lua)", "Auto DpFileList.bin Generator",
        "Stadion-Server Prüfung", "Mod-Konflikt & Sider-Log Prüfung",
        "FL27 Switcher (Gameplay / Thema / LUT / BGM)",
        "SPEICHERDATEN", "SPEICHER & DIAGNOSE",
        "Schnell-Snapshots auf SSD (3 Slots)", "Karriere & Save Web-Bridge (LAN :8027)",
        "Spielstände auf USB sichern", "Spielstände von USB wiederherstellen",
        "Spiel von USB auf SSD kopieren", "Shader-Cache leeren (RADV / DXVK)",
        "Online-Server & Ping-Test", "Mikrofon testen (DualSense / Headset)",
        "GITHUB ISSUES", "AUF KO-FI UNTERSTÜTZEN", "Mit Handykamera scannen",
        "QR-CODE WÄHLEN", "Fehler auf GitHub melden", "Entwickler unterstützen (Ko-fi)",
        "Gameplay-Engine (dt18_all.cpk)", "Menü- & Anzeigetafel-Farbe",
        "Beleuchtungsprofil (LUT)", "Controller-Symbole (HUD)",
        "Klassische Teams & Legenden", "Geisterspiele (Leere Stadien)",
        "Tor-Wiederholungen", "Hintergrundmusik (BGM-Paket)",
        "Offizielle Datenbank (EDIT00000000)",
        "Beibehalten", "v1.20 wiederherstellen", "Bereit — Optionen wählen und Anwenden drücken.",
        "SIDER MOD-MANAGER",
        "Tab", "Navigieren", "Ändern", "Speichern", "Anwenden", "Anwenden & Zurück", "Zurück",
        "Durchsuchen", "Seite", "EIN / AUS", "Fertig",
        "Benutzerdefiniert", "Auto", "Alle Online-Spiele", "Nur Freundschaftsräume",
        "DualSense-Lautsprecher", "Headset / PS5 Auto", "TV / Hauptaudio",
        "EIN (Standard)", "Beim Start leeren", "Voll (Licht+Pfiff+FX)", "Nur Leuchtleiste",
        "EIN (Freigeschaltet)", "AUS (Original)",
        "Anstoß  •  Sider EIN", "Anstoß  •  Schnellstart", "Einstellungen gespeichert",
        "FL27 SWITCHER  •  PS5 NATIV", "FL27 SWITCHER  •  (* Ungespeichert)",
        "Fehler & Probleme melden",
        "Einen Bug, Absturz oder Mod-/Online-Fehler gefunden?",
        "Scanne den QR-Code rechts für GitHub Issues.",
        "Bitte PS5-Firmware, Spiel (FL 27 / PES 21),",
        "Sider-/Online-Modus & Schritte angeben.",
        "Zukünftige PS5-Ports unterstützen",
        "Gefällt dir Football Life 2027 & PES 2021 auf PS5?",
        "Scanne den QR-Code rechts für Updates & neue Ports.",
        "Jeder Beitrag hilft, diese PS5-Ports kostenlos zu halten.",
        "Vielen Dank für deine Unterstützung!",
        "1 / 2  •  HOCH / RUNTER zum Wechseln", "2 / 2  •  HOCH / RUNTER zum Wechseln",
        "INTERNE SSD-SNAPSHOTS", "Slot", "Gespeichert", "Leer",
        "Slot wählen", "Speichern", "Wiederherstellen",
        "Leicht (Sprint)", "Stark (Pro)", "EIN (Leise)", "EIN (L1 halten)",
        "Über Add-ons laden", "Bitte warten...", "FL27 Switcher wird angewendet...",
        "Spiel nicht gefunden — USB verbinden & Dreieck drücken"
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
            else if (cp == '[') cp = ']';
            else if (cp == ']') cp = '[';
            else if (cp == '<') cp = '>';
            else if (cp == '>') cp = '<';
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
