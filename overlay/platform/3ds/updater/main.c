#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <curl/curl.h>
#include <jansson.h>
#include <mbedtls/pk.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include <zlib.h>
#include "trust.h"
#ifdef __3DS__
#include <3ds.h>
#include <malloc.h>
#ifndef PUE_EMBEDDED
u32 __stacksize__ = 256 * 1024;
#endif
#define ROOT "sdmc:/3ds/GodotPUE47/"
#else
#define ROOT "./"
#endif

#define SERVER "https://pue-launcher.pklyran.workers.dev/"
#define GAME ROOT "Game.pck"
#define BACKUP ROOT "Game.pck.backup"
#define NEXT ROOT "Game.pck.new"
#define STATE ROOT "installed.txt"
#define BLOCK (64 * 1024)
static unsigned char input[BLOCK], output[BLOCK];
static bool cancelled;
static bool automatic;
static CURL *client;

typedef struct {
    char version[40], hash[65];
    unsigned issue, parts;
    size_t size, compressed;
} Release;

static bool stop_requested(void) {
#ifdef __3DS__
    if (!aptMainLoop()) cancelled = true;
    hidScanInput();
    if (hidKeysDown() & (KEY_B | KEY_START)) cancelled = true;
#endif
    return cancelled;
}

static int progress(void *ctx, curl_off_t total, curl_off_t now, curl_off_t up, curl_off_t sent) {
    (void)ctx; (void)total; (void)now; (void)up; (void)sent;
    return stop_requested();
}

static bool hash_equal(const unsigned char digest[32], const char *expected) {
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + 2*i, 3, "%02x", digest[i]);
    return expected && strcmp(hex, expected) == 0;
}

typedef struct {
    unsigned char *memory;
    FILE *file;
    size_t used, capacity;
} Sink;

static size_t receive(char *data, size_t unit, size_t count, void *ctx) {
    Sink *sink = ctx;
    if (!unit || count > (sink->capacity - sink->used) / unit) return 0;
    size_t n = unit * count;
    if (sink->file) {
        if (fwrite(data, 1, n, sink->file) != n) return 0;
    } else {
        memcpy(sink->memory + sink->used, data, n);
    }
    sink->used += n;
    return n;
}

static bool fetch(const char *path, Sink *sink) {
    char url[256];
    if (snprintf(url, sizeof(url), SERVER "%s", path) >= (int)sizeof(url)) return false;
    curl_easy_setopt(client, CURLOPT_URL, url);
    curl_easy_setopt(client, CURLOPT_WRITEDATA, sink);
    CURLcode result = curl_easy_perform(client);
    long status = 0;
    curl_easy_getinfo(client, CURLINFO_RESPONSE_CODE, &status);
    if (result != CURLE_OK || status != 200 || !sink->used) {
        printf("HTTP %ld / %s\n", status, curl_easy_strerror(result));
        return false;
    }
    return true;
}

static bool signed_index(const Sink *index, const Sink *signature) {
    unsigned char raw[512], digest[32];
    size_t len = 0;
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = mbedtls_base64_decode(raw, sizeof(raw), &len, signature->memory, signature->used) == 0 &&
        mbedtls_sha256_ret(index->memory, index->used, digest, 0) == 0 &&
        mbedtls_pk_parse_public_key(&pk, (const unsigned char *)public_key, sizeof(public_key)) == 0 &&
        mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, digest, sizeof(digest), raw, len) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

static bool valid_hash(const char *s) {
    return s && strlen(s) == 64 && strspn(s, "0123456789abcdef") == 64;
}

static bool parse_release(json_t *index, Release *release) {
    json_int_t issue = json_integer_value(json_object_get(index, "emissao"));
    if (issue < 46 || issue > UINT32_MAX || json_integer_value(json_object_get(index,"formato")) != 1) return false;
    size_t i;
    json_t *channel;
    json_array_foreach(json_object_get(index,"canais"), i, channel) {
        const char *id = json_string_value(json_object_get(channel,"id"));
        if (!id || strcmp(id, "completo")) continue;
        const char *version, *path, *hash;
        if (json_unpack(channel, "{s:s,s:s,s:s}", "versao",&version,"manifesto",&path,"sha256",&hash)) return false;
        if (!*version || strlen(version) >= sizeof(release->version) ||
            strspn(version,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-_") != strlen(version) ||
            strncmp(path,"canais/completo/",16) || strstr(path,"..") || !valid_hash(hash)) return false;
        unsigned char *data = malloc(1024*1024);
        if (!data) return false;
        Sink manifest = {data,NULL,0,1024*1024};
        unsigned char digest[32];
        bool verified = fetch(path,&manifest) && !mbedtls_sha256_ret(data,manifest.used,digest,0) && hash_equal(digest,hash);
        json_t *root = verified ? json_loadb((char*)data,manifest.used,JSON_REJECT_DUPLICATES,NULL) : NULL;
        free(data);
        if (!root) return false;
        const char *ver, *pckhash, *name, *canal;
        json_int_t bytes, gz, parts, format;
        bool valid = json_unpack(root, "{s:I,s:s,s:s,s:{s:s,s:s,s:I,s:I,s:I}}",
            "formato",&format,"canal",&canal,"versao",&ver,"pck","caminho",&name,"sha256",&pckhash,
            "tamanho",&bytes,"gz",&gz,"partes",&parts) == 0 &&
            format == 1 && !strcmp(canal,id) && !strcmp(ver,version) && !strcmp(name,"PokemonUltimateEvolved.pck") &&
            valid_hash(pckhash) && bytes >= 40 && bytes < INT32_MAX && gz > 0 && gz < INT32_MAX && parts >= 0 && parts <= 1000;
        if (valid) {
            strcpy(release->version,version);
            strcpy(release->hash,pckhash);
            release->issue = issue;
            release->parts = parts;
            release->size = bytes;
            release->compressed = gz;
        }
        json_decref(root);
        return valid;
    }
    return false;
}

static bool latest(Release *release) {
    static unsigned char body[128*1024], sig[1024];
    Sink index = {body,NULL,0,sizeof(body)}, signature = {sig,NULL,0,sizeof(sig)};
    if (!fetch("indice.json",&index) || !fetch("indice.json.sig",&signature) || !signed_index(&index,&signature)) return false;
    json_t *root = json_loadb((char*)body,index.used,JSON_REJECT_DUPLICATES,NULL);
    if (!root) return false;
    bool ok = parse_release(root,release);
    json_decref(root);
    return ok;
}

static long file_size(const char *path) {
    struct stat st;
    return stat(path,&st) == 0 ? (long)st.st_size : -1;
}

static bool compatible(const unsigned char *data, size_t n) {
    uint32_t header[5]; // ARM11 and test host use little-endian words.
    if (n < sizeof(header) || memcmp(data,"GDPC",4)) return false;
    memcpy(header,data,sizeof(header));
    return header[1]>=2 && header[1]<=4 && header[2]==4 && header[3]<=7;
}

static bool verify_file(const char *path, const Release *r) {
    if (file_size(path) != (long)r->size) return false;
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    unsigned char digest[32];
    bool ok = mbedtls_sha256_starts_ret(&sha,0) == 0;
    size_t done = 0;
    while (ok && done < r->size && !stop_requested()) {
        size_t n = fread(input,1,sizeof(input),file);
        if (!done && !compatible(input,n)) {
            puts("PCK incompativel com Godot 4.7.");
            ok = false;
            break;
        }
        ok = n && !mbedtls_sha256_update_ret(&sha,input,n);
        done += n;
        if (done % (8*1024*1024) == 0) printf("\rSHA-256 %u%%  ",(unsigned)(100ull*done/r->size));
    }
    ok = ok && done == r->size && !ferror(file) && !mbedtls_sha256_finish_ret(&sha,digest) && hash_equal(digest,r->hash);
    mbedtls_sha256_free(&sha);
    fclose(file);
    printf("\n");
    return ok;
}

static void part_path(char *out, const Release *r, unsigned i) {
    snprintf(out,128,ROOT "update-%.64s-%03u.gz",r->hash,i);
}

static unsigned part_count(const Release *r) { return r->parts ? r->parts : 1; }

static void clear_cache(const Release *r) {
    for (unsigned i=0;i<part_count(r);i++) {
        char path[128];
        part_path(path,r,i);
        remove(path);
    }
}

static bool download(const Release *r) {
    size_t remaining = r->compressed;
    for (unsigned i=0;i<part_count(r);i++) {
        if (stop_requested()) return false;
        char saved[128], remote[128];
        part_path(saved,r,i);
        printf("Parte %u/%u ",i+1,part_count(r));
        long cached = file_size(saved);
        if (cached > 0 && (size_t)cached <= remaining) {
            remaining -= cached;
            puts("no SD");
            continue;
        }
        if (r->parts) snprintf(remote,sizeof(remote),"objetos/%s.gz.%03u",r->hash,i);
        else snprintf(remote,sizeof(remote),"objetos/%s.gz",r->hash);
        FILE *f = fopen(ROOT "download.tmp","wb");
        if (!f) return false;
        Sink dst = {NULL,f,0,remaining};
        bool ok = fetch(remote,&dst);
        if (fclose(f)) ok = false;
        if (!ok || rename(ROOT "download.tmp",saved)) {
            remove(ROOT "download.tmp");
            return false;
        }
        remaining -= dst.used;
        puts("OK");
    }
    if (remaining) {
        clear_cache(r);
        return false;
    }
    return true;
}

static bool unpack(const Release *r) {
    z_stream stream = {0};
    if (inflateInit2(&stream,16 + MAX_WBITS) != Z_OK) return false;
    FILE *out = fopen(NEXT,"wb");
    bool ok = out != NULL;
    size_t written = 0;
    int status = Z_OK;
    for (unsigned i=0;ok && i<part_count(r);i++) {
        char path[128];
        part_path(path,r,i);
        FILE *f = fopen(path,"rb");
        if (!f) { ok = false; break; }
        size_t n;
        while (ok && (n=fread(input,1,sizeof(input),f))) {
            if (stop_requested()) { ok=false; break; }
            stream.next_in = input;
            stream.avail_in = n;
            while (ok && stream.avail_in) {
                if (status == Z_STREAM_END) { ok = false; break; }
                stream.next_out = output;
                stream.avail_out = sizeof(output);
                status = inflate(&stream,Z_NO_FLUSH);
                size_t size = sizeof(output)-stream.avail_out;
                ok = (status == Z_OK || status == Z_STREAM_END) && size <= r->size-written &&
                    fwrite(output,1,size,out) == size;
                written += size;
            }
        }
        if (ferror(f)) ok = false;
        fclose(f);
        printf("\rExtraindo %u%%  ",(unsigned)(100ull*written/r->size));
    }
    puts("");
    inflateEnd(&stream);
    if (out && fclose(out)) ok = false;
    if (status == Z_DATA_ERROR || (ok && (status != Z_STREAM_END || written != r->size))) {
        clear_cache(r);
        return false;
    }
    if (!ok) return false;
    if (verify_file(NEXT,r)) return true;
    if (!cancelled) clear_cache(r);
    return false;
}

static bool record_version(const Release *r) {
    FILE *f = fopen(STATE ".tmp","w");
    if (!f) return false;
    bool ok = fprintf(f,"%u %s %s\n",r->issue,r->version,r->hash) > 0;
    if (fclose(f) || !ok) return false;
    if (remove(STATE) && errno != ENOENT) return false;
    return rename(STATE ".tmp",STATE) == 0;
}

static bool activate(const Release *r) {
    bool had_game = file_size(GAME) >= 0;
    if (had_game) {
        if (remove(BACKUP) && errno != ENOENT) return false;
        if (rename(GAME,BACKUP)) return false;
    }
    if (rename(NEXT,GAME)) {
        if (had_game && rename(BACKUP,GAME)) puts("Recupere Game.pck.backup no SD.");
        return false;
    }
    clear_cache(r);
    if (!record_version(r)) puts("Versao instalada. Falha ao salvar registro.");
    return true;
}

static bool confirm(void) {
#ifdef __3DS__
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        if (down & (KEY_START | KEY_B)) break;
        if (down & KEY_A) return true;
        gspWaitForVBlank();
    }
#endif
    cancelled = true;
    return false;
}

static bool run_updater(void) {
    if (file_size(GAME)<0 && file_size(BACKUP)>=0) {
        if (rename(BACKUP,GAME)) return false;
        puts("Pacote anterior recuperado.");
    }
    unsigned issue = 0;
    char version[40] = "?", hash[65] = "";
    FILE *state = fopen(STATE,"r");
    if (state) {
        if (fscanf(state,"%u %39s %64s",&issue,version,hash) != 3) issue=0;
        fclose(state);
    }
    if (automatic && stop_requested()) return false;
    puts("Consultando o canal completo...");
    Release r = {0};
    if (!latest(&r)) { puts("Falha de rede, assinatura ou manifesto."); return false; }
    if (r.issue < issue) { puts("Indice mais antigo que o instalado."); return false; }
    printf("No SD: %s\nDisponivel: %s\n",issue ? version : "verificar",r.version);
    if (file_size(GAME) == (long)r.size && issue && !strcmp(hash,r.hash)) {
        if (automatic) return true;
        puts("Atualizado. A verifica integridade.\nB ou START sai.");
        if (!confirm()) return true;
    }
    if (verify_file(GAME,&r)) {
        record_version(&r);
        puts("Pacote atual verificado.");
        return true;
    }
    if (cancelled) return false;
    printf("Baixar %lu MiB. Reserve %lu MiB.\n",(unsigned long)(r.compressed>>20),
        (unsigned long)(((uint64_t)r.size+r.compressed)/(1024*1024)+8));
    puts(automatic ? "B adia e abre a versao instalada." : "A instala. B cancela.");
    if (!automatic && !confirm()) return false;
    curl_easy_setopt(client,CURLOPT_TIMEOUT,0L);
    curl_easy_setopt(client,CURLOPT_CONNECTTIMEOUT,30L);
    if (remove(NEXT) && errno != ENOENT) return false;
    if (!download(&r)) { puts("Download incompleto. Abra para retomar."); return false; }
    if (!unpack(&r)) {
        remove(NEXT);
        puts("Falha ao extrair ou verificar o pacote.");
        return false;
    }
    if (!activate(&r)) { puts("Falha ao trocar os arquivos."); return false; }
    puts("Atualizacao concluida!");
    return true;
}

static bool setup_network(void) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) return false;
    client = curl_easy_init();
    if (!client) return false;
    struct curl_blob roots = {(void*)tls_roots,sizeof(tls_roots)-1,CURL_BLOB_NOCOPY};
    return !curl_easy_setopt(client,CURLOPT_CAINFO_BLOB,&roots) &&
        !curl_easy_setopt(client,CURLOPT_USERAGENT,"PUEUpdater-3DS/1.0") &&
        !curl_easy_setopt(client,CURLOPT_HTTP_VERSION,CURL_HTTP_VERSION_1_1) &&
        !curl_easy_setopt(client,CURLOPT_CONNECTTIMEOUT,automatic ? 5L : 30L) &&
        !curl_easy_setopt(client,CURLOPT_TIMEOUT,automatic ? 12L : 60L) &&
        !curl_easy_setopt(client,CURLOPT_LOW_SPEED_TIME,60L) &&
        !curl_easy_setopt(client,CURLOPT_LOW_SPEED_LIMIT,1024L) &&
        !curl_easy_setopt(client,CURLOPT_FAILONERROR,1L) &&
        !curl_easy_setopt(client,CURLOPT_WRITEFUNCTION,receive) &&
        !curl_easy_setopt(client,CURLOPT_NOPROGRESS,0L) &&
        !curl_easy_setopt(client,CURLOPT_XFERINFOFUNCTION,progress);
}

#ifdef __3DS__
int pue_update(bool at_start) {
    automatic = at_start;
    cancelled = false;
    osSetSpeedupEnable(true);
    puts("PUE Updater | New 3DS XL\n");
    if (automatic) puts("B pula a atualizacao.");
    bool ok = false;
    u32 *buffer = memalign(4096,1024*1024);
    if (buffer && R_SUCCEEDED(socInit(buffer,1024*1024))) {
        if (setup_network()) {
            ok = run_updater();
            if (!ok && !cancelled) puts("Confira o Wi-Fi, a data e o espaco no SD.");
        } else puts("Falha ao iniciar HTTPS.");
        if (client) curl_easy_cleanup(client);
        curl_global_cleanup();
        socExit();
    } else puts("Falha ao iniciar rede.");
    free(buffer);
    return ok ? 0 : (cancelled ? 1 : 2);
}

#ifndef PUE_EMBEDDED
int main(void) {
    gfxInitDefault();
    consoleInit(GFX_TOP,NULL);
    pue_update(false);
    puts("START para fechar.");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    return 0;
}
#endif
#endif
