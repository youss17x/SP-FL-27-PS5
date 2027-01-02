/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 PS5 — Native FL27 Switcher (.NET Single-File Bundle Resource Extractor)
 * Reads embedded CPK & Lua payloads directly from FL27 Switcher.exe on PS5
 * with zero external dependencies and zero extra disk space. */
#ifndef SPFL27_SWITCHER_H
#define SPFL27_SWITCHER_H

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct SpflSwitcherCfg {
    int loaded;
    int available;    /* 1 if FL27 Switcher.exe exists in game_dir */
    int gameplay;     /* 0=GP FL27, 1=GP FL26, 2=GP FL25, 3=GP FL24, 4=GP FL23, 5=GP PES21, 6=GP PES20 */
    int theme;        /* 0=red, 1=blue, 2=cyan, 3=green, 4=orange, 5=violet, 6=yellow */
    int lighting;     /* 0=dynamic, 1=natural, 2=warm */
    int controller;   /* 0=ps5, 1=ps4, 2=ps3, 3=xbox */
    int classics;     /* 0=off (stock), 1=on (4B) */
    int lockdown;     /* 0=off, 1=on */
    int replay;       /* 1=on, 0=off */
    int bgm;          /* 0=default, 1=FL26, 2=FL25, 3=FL24v2, 4=FL24, 5=FL23, 6=Execo, 7=Trapped, 8=Wicked */
    int bgm_avail;    /* 1 if bgm_packs/ is installed */
} SpflSwitcherCfg;

static const char *const k_sw_bgm_ini[9]  = {
    "default", "fl26", "fl25", "fl24v2", "fl24", "fl23", "execo", "trapped", "wicked"
};
static const char *const k_sw_bgm_lbl[9]  = {
    "Default (FL27)", "FL26 BGM", "FL25 BGM", "FL24 v2 (Remixes)",
    "FL24 BGM", "FL23 BGM", "Execo BGM", "Trapped BGM", "Wicked BGM"
};
static const char *const k_sw_bgm_file[9] = {
    "Default.cpk", "FL26.cpk", "FL25.cpk", "FL24v2.cpk",
    "FL24.cpk", "FL23.cpk", "Execo.cpk", "Trapped.cpk", "Wicked.cpk"
};

static const char *const k_sw_gp_labels[7]  = { "GP FL27", "GP FL26", "GP FL25", "GP FL24", "GP FL23", "GP PES21", "GP PES20" };
static const char *const k_sw_gp_res[7]     = {
    "FL27Switcher.Resources.dt18_GP_FL27.cpk",
    "FL27Switcher.Resources.dt18_GP_FL26.cpk",
    "FL27Switcher.Resources.dt18_GP_FL25.cpk",
    "FL27Switcher.Resources.dt18_GP_FL24.cpk",
    "FL27Switcher.Resources.dt18_GP_FL23.cpk",
    "FL27Switcher.Resources.dt18_GP_PES21.cpk",
    "FL27Switcher.Resources.dt18_GP_PES20.cpk"
};

static const char *const k_sw_theme_ini[7]  = { "red", "blue", "cyan", "green", "orange", "violet", "yellow" };
static const char *const k_sw_theme_lbl[7]  = { "Red (Default)", "Blue", "Cyan", "Green", "Orange", "Violet", "Yellow" };
static const char *const k_sw_theme_cpk[7]  = {
    "FL27Switcher.Resources.SMK_Addtheme_red.cpk",
    "FL27Switcher.Resources.SMK_Addtheme_blue.cpk",
    "FL27Switcher.Resources.SMK_Addtheme_cyan.cpk",
    "FL27Switcher.Resources.SMK_Addtheme_green.cpk",
    "FL27Switcher.Resources.SMK_Addtheme_orange.cpk",
    "FL27Switcher.Resources.SMK_Addtheme_violet.cpk",
    "FL27Switcher.Resources.SMK_Addtheme_yellow.cpk"
};
static const char *const k_sw_theme_lua[7]  = {
    "FL27Switcher.Resources.SPcolor_RED.lua",
    "FL27Switcher.Resources.SPcolor_BLUE.lua",
    "FL27Switcher.Resources.SPcolor_CYAN.lua",
    "FL27Switcher.Resources.SPcolor_GREEN.lua",
    "FL27Switcher.Resources.SPcolor_ORANGE.lua",
    "FL27Switcher.Resources.SPcolor_VIOLET.lua",
    "FL27Switcher.Resources.SPcolor_YELLOW.lua"
};

static const char *const k_sw_lut_ini[3]    = { "dynamic", "natural", "warm" };
static const char *const k_sw_lut_lbl[3]    = { "Dynamic (FL27)", "Natural", "Warm" };
static const char *const k_sw_lut_res[3]    = {
    "FL27Switcher.Resources.SMK_AddLUT_Dynamic.cpk",
    "FL27Switcher.Resources.SMK_AddLUT_Natural.cpk",
    "FL27Switcher.Resources.SMK_AddLUT_Warm.cpk"
};

static const char *const k_sw_ctrl_ini[4]   = { "ps5", "ps4", "ps3", "xbox" };
static const char *const k_sw_ctrl_lbl[4]   = { "PS5 DualSense", "PS4 DualShock", "PS3", "Xbox" };
static const char *const k_sw_ctrl_res[4]   = {
    "FL27Switcher.Resources.SMK_Addcontrol_ps5.cpk",
    "FL27Switcher.Resources.SMK_Addcontrol_ps4.cpk",
    "FL27Switcher.Resources.SMK_Addcontrol_ps3.cpk",
    "FL27Switcher.Resources.SMK_Addcontrol_xbox.cpk"
};

static uint16_t sw_rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t sw_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t sw_rd64(const uint8_t *p) {
    return (uint64_t)sw_rd32(p) | ((uint64_t)sw_rd32(p + 4) << 32);
}

static int sw_ci_eq(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return 0;
    }
    return *a == 0 && *b == 0;
}

static void spfl_switcher_load(const char *game_dir, SpflSwitcherCfg *s)
{
    memset(s, 0, sizeof(*s));
    s->replay = 1;
    if (!game_dir || !game_dir[0]) return;

    char exep[1024];
    snprintf(exep, sizeof(exep), "%s/FL27 Switcher.exe", game_dir);
    struct stat st;
    if (stat(exep, &st) == 0 && st.st_size > 1000000) s->available = 1;

    snprintf(exep, sizeof(exep), "%s/bgm_packs/FL26.cpk", game_dir);
    if (stat(exep, &st) == 0 && st.st_size > 1024) s->bgm_avail = 1;

    char inip[1024];
    snprintf(inip, sizeof(inip), "%s/switcher.ini", game_dir);
    FILE *fp = fopen(inip, "rb");
    if (!fp) { s->loaded = s->available; return; }
    s->loaded = 1;

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        while (*v == ' ' || *v == '\t') v++;
        size_t kl = strlen(k), vl = strlen(v);
        while (kl > 0 && (k[kl - 1] == ' ' || k[kl - 1] == '\t' || k[kl - 1] == '\r' || k[kl - 1] == '\n')) k[--kl] = 0;
        while (vl > 0 && (v[vl - 1] == ' ' || v[vl - 1] == '\t' || v[vl - 1] == '\r' || v[vl - 1] == '\n')) v[--vl] = 0;

        if (sw_ci_eq(k, "Gameplay")) {
            for (int i = 0; i < 7; i++) if (sw_ci_eq(v, k_sw_gp_labels[i])) s->gameplay = i;
        } else if (sw_ci_eq(k, "Theme")) {
            for (int i = 0; i < 7; i++) if (sw_ci_eq(v, k_sw_theme_ini[i])) s->theme = i;
        } else if (sw_ci_eq(k, "RenderLighting")) {
            for (int i = 0; i < 3; i++) if (sw_ci_eq(v, k_sw_lut_ini[i])) s->lighting = i;
        } else if (sw_ci_eq(k, "Controller")) {
            for (int i = 0; i < 4; i++) if (sw_ci_eq(v, k_sw_ctrl_ini[i])) s->controller = i;
        } else if (sw_ci_eq(k, "ClassicTeams")) {
            s->classics = sw_ci_eq(v, "on") ? 1 : 0;
        } else if (sw_ci_eq(k, "Lockdown")) {
            s->lockdown = sw_ci_eq(v, "on") ? 1 : 0;
        } else if (sw_ci_eq(k, "Replay")) {
            s->replay = sw_ci_eq(v, "off") ? 0 : 1;
        } else if (sw_ci_eq(k, "BGM")) {
            for (int i = 0; i < 9; i++) if (sw_ci_eq(v, k_sw_bgm_ini[i])) s->bgm = i;
        }
    }
    fclose(fp);
}

static void spfl_switcher_save_ini(const char *game_dir, const SpflSwitcherCfg *s)
{
    char inip[1024];
    snprintf(inip, sizeof(inip), "%s/switcher.ini", game_dir);
    FILE *fp = fopen(inip, "wb");
    if (!fp) return;
    fprintf(fp,
            "Gameplay=%s\r\n"
            "Controller=%s\r\n"
            "Theme=%s\r\n"
            "RenderLighting=%s\r\n"
            "ClassicTeams=%s\r\n"
            "Lockdown=%s\r\n"
            "Replay=%s\r\n"
            "BGM=%s\r\n",
            k_sw_gp_labels[s->gameplay % 7],
            k_sw_ctrl_ini[s->controller % 4],
            k_sw_theme_ini[s->theme % 7],
            k_sw_lut_ini[s->lighting % 3],
            s->classics ? "on" : "off",
            s->lockdown ? "on" : "off",
            s->replay ? "on" : "off",
            k_sw_bgm_ini[s->bgm % 9]);
    fclose(fp);
}

typedef struct SwResEntry {
    char     name[96];
    uint64_t abs_off; /* offset in FL27 Switcher.exe pointing to 4-byte length prefix */
} SwResEntry;

typedef struct SwBundleIndex {
    SwResEntry entries[64];
    int        count;
} SwBundleIndex;

static int sw_coded_sz(const uint32_t *rows, const int *tbls, int n, int tag_bits)
{
    uint32_t mx = 0;
    for (int i = 0; i < n; i++) if (rows[tbls[i]] > mx) mx = rows[tbls[i]];
    return mx >= (1u << (16 - tag_bits)) ? 4 : 2;
}

static int sw_index_bundle(FILE *fp, SwBundleIndex *idx)
{
    memset(idx, 0, sizeof(*idx));
    if (fseeko(fp, 0, SEEK_END) != 0) return -1;
    off_t fsize = ftello(fp);
    if (fsize < 512 * 1024) return -1;

    /* 1. Locate .NET Single-File BundleSignature in PE stub (first 512 KB) */
    size_t stub_sz = 512 * 1024;
    uint8_t *stub = (uint8_t *)malloc(stub_sz);
    if (!stub) return -1;
    if (fseeko(fp, 0, SEEK_SET) != 0 || fread(stub, 1, stub_sz, fp) != stub_sz) {
        free(stub);
        return -1;
    }
    static const uint8_t bsig[32] = {
        0x8b,0x12,0x02,0xb9,0x6a,0x61,0x20,0x38,0x72,0x7b,0x93,0x02,0x14,0xd7,0xa0,0x32,
        0x13,0xf5,0xb9,0xe6,0xef,0xae,0x33,0x18,0xee,0x3b,0x2d,0xce,0x24,0xb3,0x6a,0xae
    };
    uint64_t hdr_off = 0;
    for (size_t i = 8; i + 32 <= stub_sz; i++) {
        if (stub[i] == 0x8b && memcmp(stub + i, bsig, 32) == 0) {
            hdr_off = sw_rd64(stub + i - 8);
            break;
        }
    }
    free(stub);
    if (hdr_off == 0 || (off_t)hdr_off >= fsize) return -2;

    /* 2. Parse Bundle v6 manifest to find FL27Switcher.dll offset */
    size_t msz = (size_t)(fsize - (off_t)hdr_off);
    if (msz < 32 || msz > 65536) return -3;
    uint8_t *mbuf = (uint8_t *)malloc(msz);
    if (!mbuf) return -3;
    if (fseeko(fp, (off_t)hdr_off, SEEK_SET) != 0 || fread(mbuf, 1, msz, fp) != msz) {
        free(mbuf);
        return -3;
    }
    uint32_t maj = sw_rd32(mbuf);
    uint32_t fcnt = sw_rd32(mbuf + 8);
    size_t pos = 12;
    /* Skip 7-bit length-prefixed bundleId */
    uint32_t blen = 0, shift = 0;
    while (pos < msz) {
        uint8_t b = mbuf[pos++];
        blen |= (uint32_t)(b & 0x7f) << shift;
        if (!(b & 0x80)) break;
        shift += 7;
    }
    pos += blen;
    if (maj >= 2) pos += 40;

    uint64_t dll_off = 0;
    for (uint32_t i = 0; i < fcnt && pos + 25 < msz; i++) {
        uint64_t eoff = sw_rd64(mbuf + pos); pos += 16;
        if (maj >= 6) pos += 8; /* compressedSize */
        pos += 1; /* fileType */
        uint32_t rlen = 0, rsh = 0;
        while (pos < msz) {
            uint8_t b = mbuf[pos++];
            rlen |= (uint32_t)(b & 0x7f) << rsh;
            if (!(b & 0x80)) break;
            rsh += 7;
        }
        if (pos + rlen <= msz && rlen == 16 && memcmp(mbuf + pos, "FL27Switcher.dll", 16) == 0) {
            dll_off = eoff;
            break;
        }
        pos += rlen;
    }
    free(mbuf);
    if (dll_off == 0) return -4;

    /* 3. Read first 64 KB of FL27Switcher.dll (PE + CLI header + Metadata) */
    size_t dsz = 65536;
    uint8_t *dbuf = (uint8_t *)malloc(dsz);
    if (!dbuf) return -5;
    if (fseeko(fp, (off_t)dll_off, SEEK_SET) != 0 || fread(dbuf, 1, dsz, fp) != dsz) {
        free(dbuf);
        return -5;
    }
    uint32_t lfanew = sw_rd32(dbuf + 0x3c);
    if (lfanew + 256 >= dsz) { free(dbuf); return -6; }
    uint16_t nsect = sw_rd16(dbuf + lfanew + 6);
    uint16_t optsz = sw_rd16(dbuf + lfanew + 20);
    uint16_t pmagic = sw_rd16(dbuf + lfanew + 24);
    uint32_t ddoff = lfanew + 24 + (pmagic == 0x20b ? 112u : 96u);
    uint32_t clr_rva = sw_rd32(dbuf + ddoff + 14 * 8);

    uint32_t sva[16], svsz[16], srp[16], srsz[16];
    int scnt = nsect < 16 ? nsect : 16;
    uint32_t soff0 = lfanew + 24 + optsz;
    for (int i = 0; i < scnt; i++) {
        uint32_t o = soff0 + (uint32_t)i * 40u;
        svsz[i] = sw_rd32(dbuf + o + 8);
        sva[i]  = sw_rd32(dbuf + o + 12);
        srsz[i] = sw_rd32(dbuf + o + 16);
        srp[i]  = sw_rd32(dbuf + o + 20);
    }

    uint32_t clr_off = 0, meta_off = 0, res_off = 0;
    for (int i = 0; i < scnt; i++) {
        uint32_t span = svsz[i] > srsz[i] ? svsz[i] : srsz[i];
        if (clr_rva >= sva[i] && clr_rva < sva[i] + span) clr_off = srp[i] + (clr_rva - sva[i]);
    }
    if (!clr_off || clr_off + 32 >= dsz) { free(dbuf); return -7; }
    uint32_t meta_rva = sw_rd32(dbuf + clr_off + 8);
    uint32_t meta_sz  = sw_rd32(dbuf + clr_off + 12);
    uint32_t res_rva  = sw_rd32(dbuf + clr_off + 24);
    for (int i = 0; i < scnt; i++) {
        uint32_t span = svsz[i] > srsz[i] ? svsz[i] : srsz[i];
        if (meta_rva >= sva[i] && meta_rva < sva[i] + span) meta_off = srp[i] + (meta_rva - sva[i]);
        if (res_rva >= sva[i]  && res_rva < sva[i] + span)  res_off  = srp[i] + (res_rva - sva[i]);
    }
    if (!meta_off || !res_off || meta_off + meta_sz > dsz) { free(dbuf); return -8; }

    /* 4. Parse BSJB metadata streams (#~ and #Strings) */
    const uint8_t *meta = dbuf + meta_off;
    if (memcmp(meta, "BSJB", 4) != 0) { free(dbuf); return -9; }
    uint32_t vlen = sw_rd32(meta + 12);
    uint32_t mp = 16 + vlen + 2;
    uint16_t nstr = sw_rd16(meta + mp); mp += 2;
    uint32_t tbl_off = 0, tbl_sz = 0, str_off = 0, str_sz = 0;
    for (int i = 0; i < nstr && mp + 12 < meta_sz; i++) {
        uint32_t o = sw_rd32(meta + mp);
        uint32_t z = sw_rd32(meta + mp + 4);
        mp += 8;
        const char *sn = (const char *)(meta + mp);
        size_t sl = strlen(sn);
        mp = (mp + (uint32_t)sl + 4u) & ~3u;
        if (strcmp(sn, "#~") == 0)       { tbl_off = o; tbl_sz = z; }
        else if (strcmp(sn, "#Strings") == 0) { str_off = o; str_sz = z; }
    }
    if (!tbl_off || !str_off || tbl_off + tbl_sz > meta_sz || str_off + str_sz > meta_sz) {
        free(dbuf);
        return -10;
    }

    const uint8_t *tbl = meta + tbl_off;
    const char *strs = (const char *)(meta + str_off);
    uint8_t hsz = tbl[6];
    int ssz = (hsz & 1) ? 4 : 2;
    int gsz = (hsz & 2) ? 4 : 2;
    int bsz = (hsz & 4) ? 4 : 2;
    uint64_t valid = sw_rd64(tbl + 8);
    uint32_t rows[64] = {0};
    uint32_t tp = 24;
    for (int i = 0; i < 64; i++) {
        if ((valid >> i) & 1ULL) { rows[i] = sw_rd32(tbl + tp); tp += 4; }
    }

    static const int t_tdor[]   = { 0x02, 0x01, 0x1b };
    static const int t_hconst[] = { 0x04, 0x08, 0x17 };
    static const int t_hca[]    = { 0x06,0x04,0x01,0x02,0x08,0x09,0x0a,0x00,0x0e,0x17,0x14,0x11,0x1a,0x1b,0x20,0x23,0x26,0x27,0x28,0x2a,0x2c,0x2b };
    static const int t_hfm[]    = { 0x04, 0x08 };
    static const int t_hds[]    = { 0x02, 0x06, 0x20 };
    static const int t_mrp[]    = { 0x02, 0x01, 0x1a, 0x06, 0x1b };
    static const int t_hsem[]   = { 0x14, 0x17 };
    static const int t_mdor[]   = { 0x06, 0x0a };
    static const int t_mf[]     = { 0x04, 0x06 };
    static const int t_impl[]   = { 0x26, 0x23, 0x27 };
    static const int t_cat[]    = { 0x06, 0x0a };
    static const int t_rs[]     = { 0x00, 0x1a, 0x23, 0x01 };

    int tdor   = sw_coded_sz(rows, t_tdor, 3, 2);
    int hconst = sw_coded_sz(rows, t_hconst, 3, 2);
    int hca    = sw_coded_sz(rows, t_hca, 22, 5);
    int hfm    = sw_coded_sz(rows, t_hfm, 2, 1);
    int hds    = sw_coded_sz(rows, t_hds, 3, 2);
    int mrp    = sw_coded_sz(rows, t_mrp, 5, 3);
    int hsem   = sw_coded_sz(rows, t_hsem, 2, 1);
    int mdor   = sw_coded_sz(rows, t_mdor, 2, 1);
    int mf     = sw_coded_sz(rows, t_mf, 2, 1);
    int impl   = sw_coded_sz(rows, t_impl, 3, 2);
    int cat    = sw_coded_sz(rows, t_cat, 2, 3);
    int rs     = sw_coded_sz(rows, t_rs, 4, 2);

    int rsz_tbl[0x28] = {0};
    rsz_tbl[0x00] = 2 + ssz + 3 * gsz;
    rsz_tbl[0x01] = rs + ssz + ssz;
    rsz_tbl[0x02] = 4 + ssz + ssz + tdor + (rows[0x04] >= 65536 ? 4 : 2) + (rows[0x06] >= 65536 ? 4 : 2);
    rsz_tbl[0x04] = 2 + ssz + bsz;
    rsz_tbl[0x06] = 4 + 2 + 2 + ssz + bsz + (rows[0x08] >= 65536 ? 4 : 2);
    rsz_tbl[0x08] = 2 + 2 + ssz;
    rsz_tbl[0x09] = (rows[0x02] >= 65536 ? 4 : 2) + tdor;
    rsz_tbl[0x0a] = mrp + ssz + bsz;
    rsz_tbl[0x0b] = 2 + hconst + bsz;
    rsz_tbl[0x0c] = hca + cat + bsz;
    rsz_tbl[0x0d] = hfm + bsz;
    rsz_tbl[0x0e] = 2 + hds + bsz;
    rsz_tbl[0x0f] = 2 + 4 + (rows[0x02] >= 65536 ? 4 : 2);
    rsz_tbl[0x10] = 4 + (rows[0x04] >= 65536 ? 4 : 2);
    rsz_tbl[0x11] = bsz;
    rsz_tbl[0x12] = (rows[0x02] >= 65536 ? 4 : 2) + (rows[0x14] >= 65536 ? 4 : 2);
    rsz_tbl[0x14] = 2 + ssz + tdor;
    rsz_tbl[0x15] = (rows[0x02] >= 65536 ? 4 : 2) + (rows[0x17] >= 65536 ? 4 : 2);
    rsz_tbl[0x17] = 2 + ssz + bsz;
    rsz_tbl[0x18] = 2 + (rows[0x06] >= 65536 ? 4 : 2) + hsem;
    rsz_tbl[0x19] = (rows[0x02] >= 65536 ? 4 : 2) + mdor + mdor;
    rsz_tbl[0x1a] = ssz;
    rsz_tbl[0x1b] = bsz;
    rsz_tbl[0x1c] = 2 + mf + ssz + (rows[0x1a] >= 65536 ? 4 : 2);
    rsz_tbl[0x1d] = 4 + (rows[0x04] >= 65536 ? 4 : 2);
    rsz_tbl[0x20] = 4 + 2 + 2 + 2 + 2 + 4 + bsz + ssz + ssz;
    rsz_tbl[0x21] = 4;
    rsz_tbl[0x22] = 12;
    rsz_tbl[0x23] = 2 + 2 + 2 + 2 + 4 + bsz + ssz + ssz + bsz;
    rsz_tbl[0x24] = 4;
    rsz_tbl[0x25] = 12;
    rsz_tbl[0x26] = 4 + ssz + bsz;
    rsz_tbl[0x27] = 4 + 4 + ssz + ssz + impl;

    for (int t = 0; t < 0x28; t++) {
        if (rows[t]) tp += rows[t] * (uint32_t)rsz_tbl[t];
    }

    uint32_t mcnt = rows[0x28];
    for (uint32_t i = 0; i < mcnt && idx->count < 64 && tp + 8 + (uint32_t)ssz + (uint32_t)impl <= tbl_sz; i++) {
        uint32_t roff = sw_rd32(tbl + tp); tp += 8;
        uint32_t nidx = (ssz == 4) ? sw_rd32(tbl + tp) : sw_rd16(tbl + tp);
        tp += (uint32_t)ssz + (uint32_t)impl;
        if (nidx < str_sz) {
            SwResEntry *e = &idx->entries[idx->count++];
            snprintf(e->name, sizeof(e->name), "%s", strs + nidx);
            e->abs_off = dll_off + (uint64_t)res_off + (uint64_t)roff;
        }
    }

    free(dbuf);
    return idx->count > 0 ? 0 : -11;
}

static int sw_extract_res(FILE *fp, const SwBundleIndex *idx, const char *res_name, const char *dst_path)
{
    uint64_t abs_off = 0;
    for (int i = 0; i < idx->count; i++) {
        if (strcmp(idx->entries[i].name, res_name) == 0) {
            abs_off = idx->entries[i].abs_off;
            break;
        }
    }
    if (!abs_off) return -1;
    if (fseeko(fp, (off_t)abs_off, SEEK_SET) != 0) return -2;
    uint8_t lbuf[4];
    if (fread(lbuf, 1, 4, fp) != 4) return -3;
    uint32_t rlen = sw_rd32(lbuf);
    if (rlen == 0 || rlen > 128u * 1024u * 1024u) return -4;

    FILE *out = fopen(dst_path, "wb");
    if (!out) return -5;
    uint8_t *cp = (uint8_t *)malloc(131072);
    if (!cp) { fclose(out); return -6; }

    uint32_t rem = rlen;
    int ok = 1;
    while (rem > 0) {
        size_t chunk = rem < 131072u ? rem : 131072u;
        if (fread(cp, 1, chunk, fp) != chunk || fwrite(cp, 1, chunk, out) != chunk) {
            ok = 0;
            break;
        }
        rem -= (uint32_t)chunk;
    }
    free(cp);
    fclose(out);
    return ok ? 0 : -7;
}

static int spfl_switcher_apply(const char *game_dir, const SpflSwitcherCfg *old_c,
                               const SpflSwitcherCfg *new_c, char *msg, size_t msg_sz)
{
    char exep[1024];
    snprintf(exep, sizeof(exep), "%s/FL27 Switcher.exe", game_dir);
    FILE *fp = fopen(exep, "rb");
    if (!fp) {
        snprintf(msg, msg_sz, "FL27 Switcher.exe not found in game folder");
        return -1;
    }
    SwBundleIndex idx;
    if (sw_index_bundle(fp, &idx) != 0) {
        fclose(fp);
        snprintf(msg, msg_sz, "Failed to read FL27 Switcher.exe bundle");
        return -2;
    }

    int applied = 0, errs = 0;
    char dst[1088];

    if (!old_c || old_c->gameplay != new_c->gameplay) {
        snprintf(dst, sizeof(dst), "%s/Data/dt18_all.cpk", game_dir);
        if (sw_extract_res(fp, &idx, k_sw_gp_res[new_c->gameplay % 7], dst) == 0) applied++; else errs++;
    }
    if (!old_c || old_c->theme != new_c->theme) {
        snprintf(dst, sizeof(dst), "%s/download/SMK_Addtheme.cpk", game_dir);
        if (sw_extract_res(fp, &idx, k_sw_theme_cpk[new_c->theme % 7], dst) == 0) applied++; else errs++;
        snprintf(dst, sizeof(dst), "%s/SiderAddons/modules/switcher/SPcolor.lua", game_dir);
        if (sw_extract_res(fp, &idx, k_sw_theme_lua[new_c->theme % 7], dst) == 0) applied++; else errs++;
    }
    if (!old_c || old_c->lighting != new_c->lighting) {
        snprintf(dst, sizeof(dst), "%s/download/SMK_AddLUT.cpk", game_dir);
        if (sw_extract_res(fp, &idx, k_sw_lut_res[new_c->lighting % 3], dst) == 0) applied++; else errs++;
    }
    if (!old_c || old_c->controller != new_c->controller) {
        snprintf(dst, sizeof(dst), "%s/download/SMK_Addcontrol.cpk", game_dir);
        if (sw_extract_res(fp, &idx, k_sw_ctrl_res[new_c->controller % 4], dst) == 0) applied++; else errs++;
    }
    if (!old_c || old_c->classics != new_c->classics) {
        snprintf(dst, sizeof(dst), "%s/SiderAddons/modules/switcher/SPclassics.lua", game_dir);
        const char *rn = new_c->classics ? "FL27Switcher.Resources.SPclassics_4B.lua"
                                         : "FL27Switcher.Resources.SPclassics_stock.lua";
        if (sw_extract_res(fp, &idx, rn, dst) == 0) applied++; else errs++;
    }
    if (!old_c || old_c->lockdown != new_c->lockdown) {
        snprintf(dst, sizeof(dst), "%s/download/SMK_Addlockdown.cpk", game_dir);
        const char *rn = new_c->lockdown ? "FL27Switcher.Resources.SMK_Addlockdown_ON.cpk"
                                         : "FL27Switcher.Resources.SMK_Addlockdown_OFF.cpk";
        if (sw_extract_res(fp, &idx, rn, dst) == 0) applied++; else errs++;
    }
    if (!old_c || old_c->replay != new_c->replay) {
        snprintf(dst, sizeof(dst), "%s/download/SMK_Addreplay.cpk", game_dir);
        const char *rn = new_c->replay ? "FL27Switcher.Resources.SMK_Addreplay_ON.cpk"
                                       : "FL27Switcher.Resources.SMK_Addreplay_OFF.cpk";
        if (sw_extract_res(fp, &idx, rn, dst) == 0) applied++; else errs++;
    }
    if (new_c->bgm_avail && (!old_c || old_c->bgm != new_c->bgm)) {
        char bgm_src[1088];
        snprintf(bgm_src, sizeof(bgm_src), "%s/bgm_packs/%s", game_dir, k_sw_bgm_file[new_c->bgm % 9]);
        snprintf(dst, sizeof(dst), "%s/download/SMK_Addmusic.cpk", game_dir);
        struct stat bst;
        if (stat(bgm_src, &bst) == 0 && bst.st_size > 0) {
            uint64_t bdone = 0, blast = 0;
            if (spfl_copy_file_chunked(bgm_src, dst, &bdone, (uint64_t)bst.st_size, NULL, NULL, NULL, &blast) == 0)
                applied++;
            else
                errs++;
        } else {
            errs++;
        }
    }

    fclose(fp);
    spfl_switcher_save_ini(game_dir, new_c);

    if (errs > 0) {
        snprintf(msg, msg_sz, "FL27 Switcher: applied %d files (%d errors)", applied, errs);
        return -3;
    }
    if (applied == 0) {
        snprintf(msg, msg_sz, "FL27 Switcher: no changes to apply");
    } else {
        snprintf(msg, msg_sz, "FL27 Switcher applied! (%d files updated)", applied);
    }
    return 0;
}

/* Auto-deploy or restore official SmokePatch FL27 EDIT00000000 directly from FL27 Switcher.exe.
 * When force_restore == 0: only writes EDIT00000000 if missing (never overwrites user's Option File).
 * When force_restore == 1: backs up existing EDIT00000000 -> .bak and writes fresh stock EDIT00000000. */
static int spfl_switcher_ensure_edit(const char *root, const char *game_dir, int force_restore,
                                     char *msg, size_t msg_sz)
{
    if (!root || !game_dir || !game_dir[0]) return -1;
    char save_dir[1024], dp[1088], bak[1088];
    spfl_resolve_save_dir(root, 0, save_dir, sizeof(save_dir));
    mkdirs(save_dir);
    snprintf(dp, sizeof(dp), "%s/EDIT00000000", save_dir);
    struct stat dst_st;
    int exists = (stat(dp, &dst_st) == 0 && S_ISREG(dst_st.st_mode) && dst_st.st_size > 1024);
    if (exists && !force_restore) return 0;

    char exep[1024];
    snprintf(exep, sizeof(exep), "%s/FL27 Switcher.exe", game_dir);
    FILE *fp = fopen(exep, "rb");
    if (!fp) {
        if (msg && msg_sz) snprintf(msg, msg_sz, "FL27 Switcher.exe not found");
        return -1;
    }
    SwBundleIndex idx;
    if (sw_index_bundle(fp, &idx) != 0) {
        fclose(fp);
        if (msg && msg_sz) snprintf(msg, msg_sz, "Failed to read FL27 Switcher.exe bundle");
        return -2;
    }
    if (exists && force_restore) {
        snprintf(bak, sizeof(bak), "%s/EDIT00000000.bak", save_dir);
        uint64_t bdone = 0, blast = 0;
        (void)spfl_copy_file_chunked(dp, bak, &bdone, (uint64_t)dst_st.st_size, NULL, NULL, NULL, &blast);
    }
    int rc = sw_extract_res(fp, &idx, "FL27Switcher.Resources.EDIT00000000", dp);
    fclose(fp);
    if (msg && msg_sz) {
        if (rc == 0)
            snprintf(msg, msg_sz, exists ? "Restored stock FL27 EDIT00000000 (old saved as .bak)"
                                         : "Installed official FL27 EDIT00000000!");
        else
            snprintf(msg, msg_sz, "Failed to extract stock EDIT00000000 (%d)", rc);
    }
    return rc;
}

#endif
