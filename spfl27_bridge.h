/*
 * spfl27_bridge.h — Full LAN Career, Save & Mod Web Bridge (HTTP :8027)
 *
 * Lets players manage Master League saves (Touchline / FL27 Manager / Editors),
 * upload .cpk / .lua mods, edit sider.ini, and inspect sider.log over Wi-Fi
 * from any PC or Phone browser — even while the game is running on PS5!
 */
#ifndef SPFL27_BRIDGE_H
#define SPFL27_BRIDGE_H

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define SPFL_BRIDGE_PORT     8027
#define SPFL_BRIDGE_MAX_BODY (32 * 1024 * 1024)   /* 32 MB cap for saves/lua/ini */
#define SPFL_BRIDGE_MAX_CPK  (256 * 1024 * 1024)  /* 256 MB cap for .cpk uploads */

static pthread_mutex_t g_bridge_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_bridge_thread;
static volatile int g_bridge_running = 0;
static volatile int g_bridge_stop = 0;
static int g_bridge_listen_fd = -1;

static char g_bridge_root[512] = "";
static char g_bridge_game_dir[512] = "";
static int  g_bridge_is_pes21 = 0;

static void spfl_bridge_set_context(const char *root, const char *game_dir, int is_pes21)
{
    pthread_mutex_lock(&g_bridge_lock);
    if (root) {
        snprintf(g_bridge_root, sizeof(g_bridge_root), "%s", root);
    }
    if (game_dir) {
        snprintf(g_bridge_game_dir, sizeof(g_bridge_game_dir), "%s", game_dir);
    }
    g_bridge_is_pes21 = is_pes21 ? 1 : 0;
    pthread_mutex_unlock(&g_bridge_lock);
}

static int spfl_bridge_is_running(void)
{
    return g_bridge_running ? 1 : 0;
}

static void spfl_bridge_get_save_dir(const char *root, int is_pes21, char *out, size_t sz)
{
    if (is_pes21) {
        char base[768];
        snprintf(base, sizeof(base),
                 "%s/prefixes/spfl27/drive_c/users/prospero/Documents/KONAMI/eFootball PES 2021 SEASON UPDATE",
                 root);
        char best[768] = "";
        long long best_mtime = -1;
        DIR *d = opendir(base);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
                char cand[1024];
                struct stat st;
                snprintf(cand, sizeof(cand), "%s/%s/save", base, e->d_name);
                if (stat(cand, &st) == 0 && S_ISDIR(st.st_mode)) {
                    if ((long long)st.st_mtime > best_mtime) {
                        best_mtime = (long long)st.st_mtime;
                        snprintf(best, sizeof(best), "%s", cand);
                    }
                }
            }
            closedir(d);
        }
        if (best[0]) {
            snprintf(out, sz, "%s", best);
        } else {
            snprintf(out, sz, "%s/save", base);
        }
    } else {
        snprintf(out, sz,
                 "%s/prefixes/spfl27/drive_c/users/prospero/Documents/SPGAME/Football Life/2027/save",
                 root);
    }
}

static void spfl_bridge_get_sider_root(const char *game_dir, char *out, size_t sz)
{
    char cand[768];
    struct stat st;
    snprintf(cand, sizeof(cand), "%s/SiderAddons", game_dir);
    if (stat(cand, &st) == 0 && S_ISDIR(st.st_mode)) {
        snprintf(out, sz, "%s", cand);
        return;
    }
    snprintf(out, sz, "%s", game_dir);
}

static void spfl_bridge_get_modules_dir(const char *game_dir, char *out, size_t sz)
{
    char sroot[768];
    spfl_bridge_get_sider_root(game_dir, sroot, sizeof(sroot));
    snprintf(out, sz, "%s/modules", sroot);
}

static void spfl_bridge_copy_file(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return; }
    unsigned char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) break;
    }
    fclose(out);
    fclose(in);
}

/* Auto-backup Master League save (ML00000000..ML00000002) silently before game launch */
static void spfl_auto_backup_ml(const char *root, int is_pes21)
{
    if (!root || !root[0]) return;
    char save_dir[768];
    spfl_bridge_get_save_dir(root, is_pes21, save_dir, sizeof(save_dir));
    DIR *d = opendir(save_dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strncmp(e->d_name, "ML0000", 6) != 0) continue;
        if (strstr(e->d_name, ".bak") || strstr(e->d_name, ".auto_bak") || strstr(e->d_name, ".tmp")) continue;
        char src[1024], dst[1024];
        snprintf(src, sizeof(src), "%s/%s", save_dir, e->d_name);
        snprintf(dst, sizeof(dst), "%s/%s.auto_bak", save_dir, e->d_name);
        struct stat st_s, st_d;
        if (stat(src, &st_s) != 0 || !S_ISREG(st_s.st_mode) || st_s.st_size <= 0) continue;
        if (stat(dst, &st_d) == 0 && st_d.st_size == st_s.st_size && st_d.st_mtime >= st_s.st_mtime)
            continue; /* Already up-to-date */
        spfl_bridge_copy_file(src, dst);
    }
    closedir(d);
}

static int spfl_bridge_valid_filename(const char *name)
{
    if (!name || !name[0]) return 0;
    size_t len = strlen(name);
    if (len > 120) return 0;
    if (name[0] == '.') return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c == '/' || c == '\\' || c < 0x20 || c == 0x7f) return 0;
        if (c == '.' && i + 1 < len && name[i + 1] == '.') return 0;
    }
    return 1;
}

static void spfl_bridge_url_decode(const char *src, char *dst, size_t dst_sz)
{
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < dst_sz; i++) {
        if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            char hex[3] = { src[i + 1], src[i + 2], 0 };
            char *endp = NULL;
            long v = strtol(hex, &endp, 16);
            if (endp && *endp == 0 && v > 0 && v < 128) {
                dst[j++] = (char)v;
                i += 2;
                continue;
            }
        }
        dst[j++] = (src[i] == '+') ? ' ' : src[i];
    }
    dst[j] = 0;
}

static int spfl_bridge_send_all(int fd, const void *buf, size_t len)
{
    const char *p = (const char *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

static void spfl_bridge_send_resp(int fd, int code, const char *status,
                                  const char *ctype, const void *body, size_t body_len)
{
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: close\r\n\r\n",
        code, status, ctype, body_len);
    if (hlen > 0) (void)spfl_bridge_send_all(fd, hdr, (size_t)hlen);
    if (body && body_len > 0) (void)spfl_bridge_send_all(fd, body, body_len);
}

static void spfl_bridge_send_json_err(int fd, int code, const char *status, const char *err)
{
    char body[256];
    int n = snprintf(body, sizeof(body), "{\"ok\":false,\"error\":\"%s\"}", err);
    spfl_bridge_send_resp(fd, code, status, "application/json", body, (size_t)n);
}

static void spfl_bridge_json_escape(const char *src, char *dst, size_t dst_sz)
{
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 2 < dst_sz; i++) {
        char c = src[i];
        if (c == '"' || c == '\\') {
            dst[j++] = '\\';
            dst[j++] = c;
        } else if ((unsigned char)c >= 0x20) {
            dst[j++] = c;
        }
    }
    dst[j] = 0;
}

static void spfl_bridge_handle_list_dir(int fd, const char *dir_path, const char *ext_filter)
{
    size_t cap = 16384;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "oom");
        return;
    }
    size_t pos = 0;
    buf[pos++] = '[';
    int first = 1;
    size_t ext_len = ext_filter ? strlen(ext_filter) : 0;

    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (e->d_name[0] == '.') continue;
            if (ext_filter && ext_len > 0) {
                size_t l = strlen(e->d_name);
                if (l <= ext_len || strcasecmp(e->d_name + l - ext_len, ext_filter) != 0) continue;
            }
            char fp[1024];
            struct stat st;
            snprintf(fp, sizeof(fp), "%s/%s", dir_path, e->d_name);
            if (stat(fp, &st) != 0 || !S_ISREG(st.st_mode)) continue;

            char esc[256];
            spfl_bridge_json_escape(e->d_name, esc, sizeof(esc));
            if (pos + 320 >= cap) {
                size_t ncap = cap * 2;
                char *nb = (char *)realloc(buf, ncap);
                if (!nb) break;
                buf = nb;
                cap = ncap;
            }
            pos += (size_t)snprintf(buf + pos, cap - pos,
                "%s{\"name\":\"%s\",\"size\":%lld,\"mtime\":%lld}",
                first ? "" : ",", esc, (long long)st.st_size, (long long)st.st_mtime);
            first = 0;
        }
        closedir(d);
    }
    buf[pos++] = ']';
    buf[pos] = 0;
    spfl_bridge_send_resp(fd, 200, "OK", "application/json", buf, pos);
    free(buf);
}

static void spfl_bridge_handle_download(int fd, const char *dir_path, const char *fname)
{
    if (!spfl_bridge_valid_filename(fname)) {
        spfl_bridge_send_json_err(fd, 400, "Bad Request", "invalid filename");
        return;
    }
    char fp[1024];
    snprintf(fp, sizeof(fp), "%s/%s", dir_path, fname);
    struct stat st;
    if (stat(fp, &st) != 0 || !S_ISREG(st.st_mode)) {
        spfl_bridge_send_json_err(fd, 404, "Not Found", "file not found");
        return;
    }
    FILE *f = fopen(fp, "rb");
    if (!f) {
        spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "open failed");
        return;
    }
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/octet-stream\r\n"
        "Content-Disposition: attachment; filename=\"%s\"\r\n"
        "Content-Length: %lld\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: close\r\n\r\n",
        fname, (long long)st.st_size);
    if (hlen > 0) (void)spfl_bridge_send_all(fd, hdr, (size_t)hlen);

    unsigned char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        if (spfl_bridge_send_all(fd, chunk, n) != 0) break;
    }
    fclose(f);
}

static void spfl_bridge_handle_text_get(int fd, const char *filepath, size_t max_tail)
{
    FILE *f = fopen(filepath, "rb");
    if (!f) {
        spfl_bridge_send_resp(fd, 200, "OK", "text/plain; charset=utf-8", "", 0);
        return;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) sz = 0;
    size_t read_sz = (size_t)sz;
    if (max_tail > 0 && read_sz > max_tail) {
        fseek(f, (long)(read_sz - max_tail), SEEK_SET);
        read_sz = max_tail;
    } else {
        fseek(f, 0, SEEK_SET);
    }
    char *buf = (char *)malloc(read_sz + 1);
    if (!buf) {
        fclose(f);
        spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "oom");
        return;
    }
    size_t n = fread(buf, 1, read_sz, f);
    fclose(f);
    buf[n] = 0;
    spfl_bridge_send_resp(fd, 200, "OK", "text/plain; charset=utf-8", buf, n);
    free(buf);
}

static void spfl_bridge_handle_upload(int fd, const char *dir_path, const char *fname,
                                      const char *ext_filter, size_t max_bytes,
                                      const char *initial_body, size_t initial_len,
                                      size_t content_length)
{
    if (!spfl_bridge_valid_filename(fname)) {
        spfl_bridge_send_json_err(fd, 400, "Bad Request", "invalid filename");
        return;
    }
    if (ext_filter && ext_filter[0]) {
        size_t l = strlen(fname), el = strlen(ext_filter);
        if (l <= el || strcasecmp(fname + l - el, ext_filter) != 0) {
            spfl_bridge_send_json_err(fd, 400, "Bad Request", "invalid file extension");
            return;
        }
    }
    if (content_length == 0 || content_length > max_bytes) {
        spfl_bridge_send_json_err(fd, 413, "Payload Too Large", "invalid size");
        return;
    }

    mkdirs(dir_path);

    char dst[1024], tmp[1024], bak[1024];
    snprintf(dst, sizeof(dst), "%s/%s", dir_path, fname);
    snprintf(tmp, sizeof(tmp), "%s/%s.bridge_tmp", dir_path, fname);
    snprintf(bak, sizeof(bak), "%s/%s.bak", dir_path, fname);

    FILE *f = fopen(tmp, "wb");
    if (!f) {
        spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "cannot write temp file");
        return;
    }

    size_t received = 0;
    if (initial_len > 0) {
        size_t to_write = initial_len > content_length ? content_length : initial_len;
        if (fwrite(initial_body, 1, to_write, f) != to_write) {
            fclose(f);
            unlink(tmp);
            spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "write error");
            return;
        }
        received += to_write;
    }

    unsigned char buf[16384];
    while (received < content_length) {
        size_t want = content_length - received;
        if (want > sizeof(buf)) want = sizeof(buf);
        ssize_t n = recv(fd, buf, want, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            fclose(f);
            unlink(tmp);
            spfl_bridge_send_json_err(fd, 400, "Bad Request", "incomplete upload");
            return;
        }
        if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) {
            fclose(f);
            unlink(tmp);
            spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "disk write failed");
            return;
        }
        received += (size_t)n;
    }
    fclose(f);

    struct stat st;
    int backed = 0;
    if (stat(dst, &st) == 0 && S_ISREG(st.st_mode)) {
        (void)unlink(bak);
        if (rename(dst, bak) == 0) backed = 1;
    }
    if (rename(tmp, dst) != 0) {
        if (backed) (void)rename(bak, dst);
        unlink(tmp);
        spfl_bridge_send_json_err(fd, 500, "Internal Server Error", "rename failed");
        return;
    }

    char resp[256];
    int rlen = snprintf(resp, sizeof(resp),
                        "{\"ok\":true,\"bytes\":%zu,\"backup\":%s}",
                        received, backed ? "true" : "false");
    spfl_bridge_send_resp(fd, 200, "OK", "application/json", resp, (size_t)rlen);
}

static const char SPFL_BRIDGE_HTML[] =
"<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>SPFL27 / PES21 • PS5 Control Panel</title>"
"<style>"
"*{box-sizing:border-box;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif}"
"body{margin:0;background:#0b1017;color:#e8eef5;padding:18px}"
".wrap{max-width:920px;margin:0 auto}"
".card{background:#131b26;border:1px solid #263448;border-radius:14px;padding:16px;margin-bottom:14px}"
"h1{margin:0 0 6px;font-size:21px;color:#4fd1ff}h2{margin:0 0 10px;font-size:15px;color:#9cc2e6}"
".sub{color:#8fa4ba;font-size:12.5px;margin:0;line-height:1.5}"
".tabs{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:14px}"
".tab{background:#131b26;color:#9cb2c9;border:1px solid #263448;border-radius:10px;padding:9px 15px;font-size:13px;font-weight:600;cursor:pointer}"
".tab.act{background:#1c7ed6;color:#fff;border-color:#4fd1ff}"
".pane{display:none}.pane.act{display:block}"
".row{display:flex;align-items:center;justify-content:space-between;padding:9px 12px;background:#0e151f;border:1px solid #1e2a3b;border-radius:10px;margin-bottom:7px;gap:10px}"
".name{font-weight:600;word-break:break-all;font-size:13.5px}.meta{color:#8fa4ba;font-size:11.5px}"
"button,a.btn{background:#1c7ed6;color:#fff;border:0;border-radius:8px;padding:8px 13px;font-size:12.5px;font-weight:600;text-decoration:none;cursor:pointer}"
"button:hover,a.btn:hover{background:#228be6}"
".up{display:flex;gap:10px;flex-wrap:wrap;align-items:center;margin-top:10px}"
"input[type=file]{color:#cbd6e2;font-size:12.5px}"
"textarea,pre{width:100%;background:#0a0f16;color:#dbe7f3;border:1px solid #263448;border-radius:10px;padding:12px;font-family:ui-monospace,Consolas,monospace;font-size:12.5px;line-height:1.45}"
"textarea{min-height:340px;resize:vertical}pre{max-height:380px;overflow:auto;white-space:pre-wrap;word-break:break-word;margin:0}"
".errline{color:#ff8f99;font-weight:600}"
"#msg{padding:10px 14px;border-radius:10px;background:#102a1d;border:1px solid #1f6f43;color:#7df2ad;display:none;margin-bottom:14px;font-size:13px}"
"</style></head><body><div class='wrap'>"
"<div class='card'><h1>PS5 Career, Save &amp; Mod Control Panel</h1>"
"<p class='sub' id='status'>Connecting to PS5...</p></div>"
"<div id='msg'></div>"
"<div class='tabs'>"
"<button class='tab act' onclick='showTab(0,this)'>Saves &amp; Career</button>"
"<button class='tab' onclick='showTab(1,this)'>CPK &amp; Lua Mods</button>"
"<button class='tab' onclick='showTab(2,this)'>sider.ini Editor</button>"
"<button class='tab' onclick='showTab(3,this)'>sider.log &amp; Errors</button>"
"</div>"
"<div id='p0' class='pane act'><div class='card'><h2>Master League, Option File &amp; Saves (Touchline / FL27 Manager)</h2>"
"<div id='saves'>Loading...</div>"
"<div class='up'><input type='file' id='saveFile'><button onclick='uploadFile(\"save\",\"saveFile\")'>Upload Save / EDIT00000000 (.bak auto-saved)</button></div></div>"
"<div class='card'><h2>Quick Guide</h2><p class='sub'>1. Save your Master League on PS5 (an automatic <code>.auto_bak</code> safety copy is also kept on every boot).<br>"
"2. Download <code>ML00000000</code> or <code>EDIT00000000</code>, edit in Touchline / FL27 Manager on PC, then upload it back here — no USB stick needed.</p></div></div>"
"<div id='p1' class='pane'><div class='card'><h2>Download Folder (.cpk Packs)</h2><div id='cpks'>Loading...</div>"
"<div class='up'><input type='file' id='cpkFile' accept='.cpk'><button onclick='uploadFile(\"cpk\",\"cpkFile\")'>Upload .cpk to download/</button></div></div>"
"<div class='card'><h2>Sider Lua Modules</h2><div id='sider'>Loading...</div>"
"<div class='up'><input type='file' id='luaFile' accept='.lua'><button onclick='uploadFile(\"sider\",\"luaFile\")'>Upload .lua Module</button></div></div></div>"
"<div id='p2' class='pane'><div class='card'><h2>Live sider.ini Editor</h2>"
"<textarea id='iniBox' spellcheck='false'></textarea>"
"<div class='up'><button onclick='saveIni()'>Save sider.ini (creates sider.ini.bak)</button><button onclick='loadIni()'>Reload</button></div></div></div>"
"<div id='p3' class='pane'><div class='card'><h2>sider.log &amp; Conflict Diagnostics</h2>"
"<p class='sub' id='logSummary' style='margin-bottom:10px'>Checking...</p>"
"<pre id='logBox'>Loading...</pre>"
"<div class='up'><button onclick='loadLog()'>Refresh sider.log</button></div></div></div>"
"</div><script>"
"function showTab(n,b){document.querySelectorAll('.pane').forEach(function(p,i){p.classList.toggle('act',i===n);});"
"document.querySelectorAll('.tab').forEach(function(t){t.classList.remove('act');});b.classList.add('act');"
"if(n===2)loadIni();if(n===3)loadLog();}"
"function note(t,err){var m=document.getElementById('msg');m.style.display='block';"
"m.style.background=err?'#2f1215':'#102a1d';m.style.borderColor=err?'#8f2832':'#1f6f43';"
"m.style.color=err?'#ff8f99':'#7df2ad';m.textContent=t;}"
"function fmt(b){return b>1048576?(b/1048576).toFixed(2)+' MB':(b/1024).toFixed(1)+' KB';}"
"function mkList(arr,kind,empty){if(!arr.length)return '<p class=\"sub\">'+empty+'</p>';"
"return arr.map(function(f){return '<div class=\"row\"><div><div class=\"name\">'+f.name+'</div><div class=\"meta\">'+fmt(f.size)+'</div></div><a class=\"btn\" href=\"/api/'+kind+'/'+encodeURIComponent(f.name)+'\">Download</a></div>';}).join('');}"
"async function refresh(){"
"var st=await (await fetch('/api/status')).json();"
"document.getElementById('status').textContent='Active Game: '+st.game+'  •  Port: '+st.port+'  •  Save Dir: '+st.save_dir;"
"document.getElementById('saves').innerHTML=mkList(await (await fetch('/api/saves')).json(),'save','No save files found yet.');"
"document.getElementById('cpks').innerHTML=mkList(await (await fetch('/api/cpks')).json(),'cpk','No .cpk files found in download/.');"
"document.getElementById('sider').innerHTML=mkList(await (await fetch('/api/sider')).json(),'sider','No Sider Lua modules found.');}"
"async function uploadFile(kind,id){var inp=document.getElementById(id);"
"if(!inp.files.length){note('Select a file first.',true);return;}"
"var f=inp.files[0];note('Uploading '+f.name+' ('+fmt(f.size)+')...',false);"
"var r=await fetch('/api/'+kind+'/'+encodeURIComponent(f.name),{method:'POST',body:f});"
"var j=await r.json();if(j.ok){note('Uploaded '+f.name+' ('+fmt(j.bytes)+')'+(j.backup?' • previous backed up as .bak':''),false);inp.value='';refresh();}"
"else{note('Upload failed: '+(j.error||'unknown'),true);}}"
"async function loadIni(){document.getElementById('iniBox').value=await (await fetch('/api/sider-ini')).text();}"
"async function saveIni(){var txt=document.getElementById('iniBox').value;"
"var r=await fetch('/api/sider-ini',{method:'POST',body:txt});var j=await r.json();"
"if(j.ok)note('Saved sider.ini ('+fmt(j.bytes)+') • backup saved as sider.ini.bak',false);else note('Save failed: '+(j.error||'unknown'),true);}"
"async function loadLog(){var txt=await (await fetch('/api/sider-log')).text();"
"var lines=txt?txt.split(/\\r?\\n/):[];var errs=0;"
"var html=lines.map(function(l){var e=l.replace(/&/g,'&amp;').replace(/</g,'&lt;');"
"if(/error|fail|cannot|missing|exception/i.test(l)){errs++;return '<span class=\"errline\">'+e+'</span>';}return e;}).join('\\n');"
"document.getElementById('logSummary').textContent=txt?('Lines: '+lines.length+'  •  Errors/Warnings detected: '+errs):'No sider.log found yet (launch game once).';"
"document.getElementById('logBox').innerHTML=html||'(empty)';}"
"refresh();</script></body></html>";

static void spfl_bridge_handle_client(int fd)
{
    struct timeval tv;
    tv.tv_sec = 10;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char req[4096];
    size_t got = 0;
    char *hdr_end = NULL;
    while (got + 1 < sizeof(req)) {
        ssize_t n = recv(fd, req + got, sizeof(req) - 1 - got, 0);
        if (n <= 0) break;
        got += (size_t)n;
        req[got] = 0;
        hdr_end = strstr(req, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end) return;

    char method[16] = "", path[512] = "";
    if (sscanf(req, "%15s %511s", method, path) != 2) return;

    char *q = strchr(path, '?');
    if (q) *q = 0;

    size_t content_len = 0;
    const char *cl = req;
    while (cl < hdr_end) {
        if (strncasecmp(cl, "Content-Length:", 15) == 0) {
            content_len = (size_t)strtoull(cl + 15, NULL, 10);
            break;
        }
        const char *nl = strstr(cl, "\r\n");
        if (!nl) break;
        cl = nl + 2;
    }
    const char *body_start = hdr_end + 4;
    size_t initial_body_len = (got > (size_t)(body_start - req))
                              ? (got - (size_t)(body_start - req)) : 0;

    char root[512], game_dir[512];
    int is_pes21 = 0;
    pthread_mutex_lock(&g_bridge_lock);
    snprintf(root, sizeof(root), "%s", g_bridge_root);
    snprintf(game_dir, sizeof(game_dir), "%s", g_bridge_game_dir);
    is_pes21 = g_bridge_is_pes21;
    pthread_mutex_unlock(&g_bridge_lock);

    char save_dir[768], sroot[768], mod_dir[768], cpk_dir[768], ini_path[896], log_path[896];
    spfl_bridge_get_save_dir(root, is_pes21, save_dir, sizeof(save_dir));
    spfl_bridge_get_sider_root(game_dir, sroot, sizeof(sroot));
    spfl_bridge_get_modules_dir(game_dir, mod_dir, sizeof(mod_dir));
    snprintf(cpk_dir, sizeof(cpk_dir), "%s/download", game_dir);
    snprintf(ini_path, sizeof(ini_path), "%s/sider.ini", sroot);
    snprintf(log_path, sizeof(log_path), "%s/sider.log", sroot);

    if (strcmp(method, "OPTIONS") == 0) {
        const char *cors =
            "HTTP/1.1 204 No Content\r\n"
            "Access-Control-Allow-Origin: *\r\n"
            "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
            "Access-Control-Allow-Headers: Content-Type\r\n"
            "Connection: close\r\n\r\n";
        (void)spfl_bridge_send_all(fd, cors, strlen(cors));
        return;
    }

    if (strcmp(method, "GET") == 0 && strcmp(path, "/") == 0) {
        spfl_bridge_send_resp(fd, 200, "OK", "text/html; charset=utf-8",
                              SPFL_BRIDGE_HTML, sizeof(SPFL_BRIDGE_HTML) - 1);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/status") == 0) {
        char esc_save[1024], esc_game[1024], body[2400];
        spfl_bridge_json_escape(save_dir, esc_save, sizeof(esc_save));
        spfl_bridge_json_escape(game_dir, esc_game, sizeof(esc_game));
        int n = snprintf(body, sizeof(body),
            "{\"ok\":true,\"game\":\"%s\",\"port\":%d,\"save_dir\":\"%s\",\"game_dir\":\"%s\"}",
            is_pes21 ? "PES 2021" : "Football Life 2027",
            SPFL_BRIDGE_PORT, esc_save, esc_game);
        spfl_bridge_send_resp(fd, 200, "OK", "application/json", body, (size_t)n);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/saves") == 0) {
        spfl_bridge_handle_list_dir(fd, save_dir, NULL);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/cpks") == 0) {
        spfl_bridge_handle_list_dir(fd, cpk_dir, ".cpk");
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/sider") == 0) {
        spfl_bridge_handle_list_dir(fd, mod_dir, ".lua");
    } else if (strcmp(path, "/api/sider-ini") == 0) {
        if (strcmp(method, "GET") == 0)
            spfl_bridge_handle_text_get(fd, ini_path, 0);
        else if (strcmp(method, "POST") == 0)
            spfl_bridge_handle_upload(fd, sroot, "sider.ini", NULL, 2 * 1024 * 1024,
                                      body_start, initial_body_len, content_len);
        else
            spfl_bridge_send_json_err(fd, 405, "Method Not Allowed", "method not allowed");
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/sider-log") == 0) {
        spfl_bridge_handle_text_get(fd, log_path, 32768);
    } else if (strncmp(path, "/api/save/", 10) == 0) {
        char fname[256];
        spfl_bridge_url_decode(path + 10, fname, sizeof(fname));
        if (strcmp(method, "GET") == 0)
            spfl_bridge_handle_download(fd, save_dir, fname);
        else if (strcmp(method, "POST") == 0)
            spfl_bridge_handle_upload(fd, save_dir, fname, NULL, SPFL_BRIDGE_MAX_BODY,
                                      body_start, initial_body_len, content_len);
        else
            spfl_bridge_send_json_err(fd, 405, "Method Not Allowed", "method not allowed");
    } else if (strncmp(path, "/api/cpk/", 9) == 0) {
        char fname[256];
        spfl_bridge_url_decode(path + 9, fname, sizeof(fname));
        if (strcmp(method, "GET") == 0)
            spfl_bridge_handle_download(fd, cpk_dir, fname);
        else if (strcmp(method, "POST") == 0)
            spfl_bridge_handle_upload(fd, cpk_dir, fname, ".cpk", SPFL_BRIDGE_MAX_CPK,
                                      body_start, initial_body_len, content_len);
        else
            spfl_bridge_send_json_err(fd, 405, "Method Not Allowed", "method not allowed");
    } else if (strncmp(path, "/api/sider/", 11) == 0) {
        char fname[256];
        spfl_bridge_url_decode(path + 11, fname, sizeof(fname));
        if (strcmp(method, "GET") == 0)
            spfl_bridge_handle_download(fd, mod_dir, fname);
        else if (strcmp(method, "POST") == 0)
            spfl_bridge_handle_upload(fd, mod_dir, fname, ".lua", SPFL_BRIDGE_MAX_BODY,
                                      body_start, initial_body_len, content_len);
        else
            spfl_bridge_send_json_err(fd, 405, "Method Not Allowed", "method not allowed");
    } else {
        spfl_bridge_send_json_err(fd, 404, "Not Found", "unknown endpoint");
    }
}

static void *spfl_bridge_worker(void *arg)
{
    (void)arg;
    while (!g_bridge_stop) {
        fd_set rfds;
        FD_ZERO(&rfds);
        int lfd = g_bridge_listen_fd;
        if (lfd < 0) break;
        FD_SET(lfd, &rfds);
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 400000;
        int rc = select(lfd + 1, &rfds, NULL, NULL, &tv);
        if (rc <= 0) continue;
        if (FD_ISSET(lfd, &rfds)) {
            int cfd = accept(lfd, NULL, NULL);
            if (cfd >= 0) {
                spfl_bridge_handle_client(cfd);
                close(cfd);
            }
        }
    }
    return NULL;
}

static int spfl_bridge_start(const char *root, const char *game_dir, int is_pes21)
{
    spfl_bridge_set_context(root, game_dir, is_pes21);
    if (g_bridge_running) return 0;

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(SPFL_BRIDGE_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(s, 8) != 0) {
        close(s);
        return -1;
    }

    g_bridge_listen_fd = s;
    g_bridge_stop = 0;
    if (pthread_create(&g_bridge_thread, NULL, spfl_bridge_worker, NULL) != 0) {
        close(s);
        g_bridge_listen_fd = -1;
        return -1;
    }
    g_bridge_running = 1;
    return 0;
}

static void spfl_bridge_stop(void)
{
    if (!g_bridge_running) return;
    g_bridge_stop = 1;
    if (g_bridge_listen_fd >= 0) {
        shutdown(g_bridge_listen_fd, SHUT_RDWR);
        close(g_bridge_listen_fd);
        g_bridge_listen_fd = -1;
    }
    (void)pthread_join(g_bridge_thread, NULL);
    g_bridge_running = 0;
}

#endif /* SPFL27_BRIDGE_H */
