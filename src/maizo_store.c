/*
 * MAIZO Store - Ethernet-only browser of vetted, pinned GitHub PS2 homebrews.
 * Uses the existing PS2IP stack; menu + downloads never touch in-game PadEmu.
 * A relay is untrusted: install only if size and ELF SHA-256 match local pins.
 */
#include "include/opl.h"
#include "include/maizo_store.h"
#include "include/maizo_store_tls.h"
#include "include/maizo_store_sha256.h"
#include "include/appsupport.h"
#include "include/ethsupport.h"
#include "include/maizo_library.h"
#include "include/menusys.h"
#include "include/maizo_oled.h"
#include "include/maizo_ui.h"
#include "include/renderman.h"
#include "include/fntsys.h"
#include "include/themes.h"
#include "include/gui.h"
#include "include/pad.h"
#include "include/ioman.h"
#include "include/lang.h"
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <strings.h>

#define STORE_RX             16384
#define STORE_MAX_HEADER     4096
#define STORE_MAX_APP        (12 * 1024 * 1024)
#define STORE_MAX_CHUNK_LINE 32
#define STORE_MAX_HTTP_LINE  256
#define STORE_MAX_TRAILERS   1024
typedef struct
{
    maizo_store_tls_t *tls;
    unsigned int remaining, received;
    int chunked, finished, needChunkCRLF;
    unsigned int buffered, bufferPos;
    unsigned char buffer[512];
} store_http_t;
typedef struct
{
    const char *id, *title, *category, *summary, *hash;
    unsigned int bytes;
    const char *credits, *license;
} store_app_t;
#include "include/maizo_store_catalog.h"

static char storeHost[64];
static int storePort;
static unsigned char storeOnline[STORE_ITEMS];
static unsigned char storeInstalledMask[STORE_ITEMS];
static char storeCatalogText[STORE_RX];
static char storeStatus[128] = "Configure um host HTTP/TCP para acessar a loja.";
static unsigned int storeProgressBytes, storeProgressTotal;

static int storeHostValid(const char *host)
{
    int len = 0;
    if (!host || !*host)
        return 0;
    for (; host[len] && len < (int)sizeof(storeHost); len++) {
        unsigned char c = (unsigned char)host[len];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '-'))
            return 0;
    }
    return len && len < (int)sizeof(storeHost);
}

static void storeReadConfig(void)
{
    const char *host = NULL;
    config_set_t *cfg = configGetByType(CONFIG_OPL);
    snprintf(storeHost, sizeof(storeHost), "raw.githubusercontent.com");
    storePort = 443;
    if (configGetStr(cfg, "maizo_store_host", &host) && storeHostValid(host))
        snprintf(storeHost, sizeof(storeHost), "%s", host);
    configGetInt(cfg, "maizo_store_port", &storePort);
    if (storePort < 1 || storePort > 65535)
        storePort = 443;
}

static void storeSetServer(void)
{
    char host[64], port[8];
    int newPort;
    snprintf(host, sizeof(host), "%s", storeHost);
    if (!guiShowKeyboard(host, sizeof(host)))
        return;
    if (!storeHostValid(host)) {
        guiMsgBox("Host invalido. Use apenas letras, numeros, ponto ou hifen.", 0, NULL);
        return;
    }
    snprintf(port, sizeof(port), "%d", storePort);
    if (!guiShowKeyboard(port, sizeof(port)))
        return;
    for (int i = 0; port[i]; i++)
        if (port[i] < '0' || port[i] > '9') {
            guiMsgBox("Porta TCP invalida.", 0, NULL);
            return;
        }
    newPort = atoi(port);
    if (newPort < 1 || newPort > 65535) {
        guiMsgBox("Porta deve estar entre 1 e 65535.", 0, NULL);
        return;
    }
    snprintf(storeHost, sizeof(storeHost), "%s", host);
    storePort = newPort;
    configSetStr(configGetByType(CONFIG_OPL), "maizo_store_host", storeHost);
    configSetInt(configGetByType(CONFIG_OPL), "maizo_store_port", storePort);
    saveConfig(CONFIG_OPL, 0);
    memset(storeOnline, 0, sizeof(storeOnline));
}

/* HTTPS 1.2 from the PS2; external host is public GitHub raw/CDN.
 * The final ELF must match the SHA-256 shipped inside this binary. */
static int storeHttpRawRead(store_http_t *http, void *output, int capacity)
{
    unsigned char *dst = (unsigned char *)output;
    unsigned int available, copy;
    if (!http || !http->tls || !output || capacity <= 0)
        return -1;
    if (http->bufferPos == http->buffered) {
        int got = maizoStoreTlsRead(http->tls, http->buffer, sizeof(http->buffer));
        if (got <= 0)
            return got;
        http->buffered = (unsigned int)got;
        http->bufferPos = 0;
    }
    available = http->buffered - http->bufferPos;
    copy = (unsigned int)capacity < available ? (unsigned int)capacity : available;
    memcpy(dst, http->buffer + http->bufferPos, copy);
    http->bufferPos += copy;
    return (int)copy;
}

static int storeHttpRawExact(store_http_t *http, void *output, int length)
{
    int offset = 0;
    while (offset < length) {
        int got = storeHttpRawRead(http, (unsigned char *)output + offset, length - offset);
        if (got <= 0)
            return 0;
        offset += got;
    }
    return 1;
}

static int storeWriteExact(int fd, const void *data, int length)
{
    const unsigned char *bytes = (const unsigned char *)data;
    int offset = 0;
    while (offset < length) {
        int written = fileXioWrite(fd, bytes + offset, length - offset);
        if (written <= 0 || written > length - offset)
            return 0;
        offset += written;
    }
    return 1;
}

static int storeHttpReadLine(store_http_t *http, char *line, int capacity)
{
    int used = 0;
    while (used < capacity - 1) {
        char c;
        if (storeHttpRawRead(http, &c, 1) != 1)
            return 0;
        if (c == '\n') {
            if (!used || line[used - 1] != '\r')
                return 0;
            line[used - 1] = '\0';
            return 1;
        }
        if ((unsigned char)c < 0x20 && c != '\t' && c != '\r')
            return 0;
        if (used && line[used - 1] == '\r')
            return 0;
        line[used++] = c;
    }
    return 0;
}

static int storeHttpRead(store_http_t *http, void *output, int capacity)
{
    unsigned char *dst = (unsigned char *)output;
    int want, got;
    if (!http || !http->tls || !output || capacity <= 0 || http->finished)
        return 0;
    if (!http->chunked) {
        if (!http->remaining) {
            http->finished = 1;
            return 0;
        }
        want = capacity;
        if (want > (int)http->remaining)
            want = http->remaining;
        got = storeHttpRawRead(http, dst, want);
        if (got <= 0)
            return -1;
        http->remaining -= got;
        http->received += got;
        return got;
    }

    if (http->needChunkCRLF) {
        char crlf[2];
        if (!storeHttpRawExact(http, crlf, 2) ||
            crlf[0] != '\r' || crlf[1] != '\n')
            return -1;
        http->needChunkCRLF = 0;
    }
    if (!http->remaining) {
        char line[STORE_MAX_CHUNK_LINE];
        unsigned int size = 0;
        int i, digits = 0;
        if (!storeHttpReadLine(http, line, sizeof(line)))
            return -1;
        {
            char *extension = strchr(line, ';');
            if (extension) {
                char *p;
                *extension++ = '\0';
                for (p = extension; *p; p++)
                    if ((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7e)
                        return -1;
            }
        }
        for (i = 0; line[i]; i++) {
            unsigned int nibble;
            char c = line[i];
            if (c >= '0' && c <= '9')
                nibble = (unsigned int)(c - '0');
            else if (c >= 'a' && c <= 'f')
                nibble = (unsigned int)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                nibble = (unsigned int)(c - 'A' + 10);
            else
                return -1;
            if (size > (STORE_MAX_APP - nibble) / 16u)
                return -1;
            size = size * 16u + nibble;
            digits++;
        }
        if (!digits || size > STORE_MAX_APP - http->received)
            return -1;
        if (!size) {
            int trailerBytes = 0;
            char trailer[STORE_MAX_HTTP_LINE];
            do {
                if (!storeHttpReadLine(http, trailer, sizeof(trailer)))
                    return -1;
                trailerBytes += (int)strlen(trailer) + 2;
                if (trailerBytes > STORE_MAX_TRAILERS)
                    return -1;
            } while (trailer[0]);
            http->finished = 1;
            return 0;
        }
        http->remaining = size;
    }
    want = capacity;
    if (want > (int)http->remaining)
        want = http->remaining;
    got = storeHttpRawRead(http, dst, want);
    if (got <= 0)
        return -1;
    http->remaining -= got;
    http->received += got;
    if (!http->remaining)
        http->needChunkCRLF = 1;
    return got;
}

static int storeHttpOpen(const char *uri, store_http_t *http, int *contentLength)
{
    char req[384], headers[STORE_MAX_HEADER + 1], path[208];
    int used = 0, count;
    int foundSize = 0, foundTransfer = 0;
    maizo_store_tls_t *s;
    if (!storeHostValid(storeHost) || !http || !contentLength)
        return 0;

    if (!strcmp(storeHost, "raw.githubusercontent.com"))
        count = snprintf(path, sizeof(path), "/maizon/MaizoOPLstore/main/site%s", uri);
    else if (!strcmp(storeHost, "cdn.jsdelivr.net"))
        count = snprintf(path, sizeof(path), "/gh/maizon/MaizoOPLstore@main/site%s", uri);
    else
        count = snprintf(path, sizeof(path), "%s", uri);
    if (count <= 0 || count >= (int)sizeof(path))
        return 0;

    s = maizoStoreTlsConnect(storeHost, (unsigned short)storePort);
    if (!s)
        return 0;
    memset(http, 0, sizeof(*http));
    http->tls = s;
    count = snprintf(req, sizeof(req),
                     "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: MAIZO-PS2/2\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
                     path, storeHost);
    if (count <= 0 || count >= (int)sizeof(req) ||
        maizoStoreTlsWrite(s, req, count) != count)
        goto fail;
    while (used < STORE_MAX_HEADER) {
        char byte;
        if (storeHttpRawRead(http, &byte, 1) != 1)
            goto fail;
        if ((unsigned char)byte < 0x20 && byte != '\r' && byte != '\n' && byte != '\t')
            goto fail;
        headers[used++] = byte;
        headers[used] = '\0';
        if (used >= 4 && !memcmp(headers + used - 4, "\r\n\r\n", 4))
            break;
    }
    if (used >= STORE_MAX_HEADER ||
        (strncmp(headers, "HTTP/1.1 200 ", 13) &&
         strncmp(headers, "HTTP/1.0 200 ", 13)))
        goto fail;

    /* Parse exact HTTP headers; don't assume capitalization from CDNs. */
    {
        char *line = strstr(headers, "\r\n");
        if (!line)
            goto fail;
        line += 2;
        while (*line != '\r' && *line != '\0') {
            char *end = strstr(line, "\r\n");
            if (!end)
                goto fail;
            if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
                char *p = line + 18;
                char *valueEnd = end;
                while (p < valueEnd && (*p == ' ' || *p == '\t'))
                    p++;
                while (valueEnd > p && (valueEnd[-1] == ' ' || valueEnd[-1] == '\t'))
                    valueEnd--;
                if (foundTransfer || (size_t)(valueEnd - p) != 7 || strncasecmp(p, "chunked", 7))
                    goto fail;
                foundTransfer = 1;
            }
            if (!strncasecmp(line, "Content-Length:", 15)) {
                char *p = line + 15;
                long n = 0;
                if (foundSize)
                    goto fail;
                while (*p == ' ' || *p == '\t')
                    p++;
                if (p == end)
                    goto fail;
                for (; p < end; p++) {
                    int digit;
                    if (*p < '0' || *p > '9')
                        goto fail;
                    digit = *p - '0';
                    if (n > (STORE_MAX_APP - digit) / 10)
                        goto fail;
                    n = n * 10 + digit;
                }
                if (n < 1 || n > STORE_MAX_APP)
                    goto fail;
                *contentLength = (int)n;
                foundSize = 1;
            }
            line = end + 2;
        }
    }
    if (foundTransfer && foundSize)
        goto fail;
    if (!foundSize && !foundTransfer)
        goto fail;
    http->chunked = foundTransfer;
    http->remaining = foundTransfer ? 0 : (unsigned int)*contentLength;
    *contentLength = foundTransfer ? -1 : *contentLength;
    return 1;
fail:
    maizoStoreTlsClose(s);
    http->tls = NULL;
    return 0;
}

static int storeHttpText(const char *uri, char output[STORE_RX])
{
    store_http_t http;
    unsigned char buf[1024];
    int length, offset = 0;
    if (!storeHttpOpen(uri, &http, &length))
        return -1;
    while (1) {
        int got = storeHttpRead(&http, buf, sizeof(buf));
        if (got < 0 || offset + got >= STORE_RX) {
            maizoStoreTlsClose(http.tls);
            return -1;
        }
        if (!got)
            break;
        memcpy(output + offset, buf, got);
        offset += got;
    }
    maizoStoreTlsClose(http.tls);
    if (length >= 0 && offset != length)
        return -1;
    output[offset] = '\0';
    return offset;
}

/* Remote metadata can mark an ID available, but ONLY if it matches the
 * release size and hash pinned locally. No remote path is ever trusted. */
static void storeRefresh(void)
{
    char *line;
    int available = 0;
    int ret;
    memset(storeOnline, 0, sizeof(storeOnline));
    if (!storeHostValid(storeHost)) {
        snprintf(storeStatus, sizeof(storeStatus), "Configure servidor: TRIANGULO (host e porta).");
        return;
    }
    guiRenderTextScreen("MAIZO Store: conectando pela Ethernet...");
    ret = ethLoadInitModules();
    if (ret != 0) {
        snprintf(storeStatus, sizeof(storeStatus), "Ethernet indisponivel (erro %d).", ret);
        return;
    }
    int received = storeHttpText("/v1/catalog", storeCatalogText);
    if ((received < 0 || strncmp(storeCatalogText, "MAIZOSTORE1\n", 12)) &&
        !strcmp(storeHost, "raw.githubusercontent.com") && storePort == 443) {
        snprintf(storeHost, sizeof(storeHost), "cdn.jsdelivr.net");
        received = storeHttpText("/v1/catalog", storeCatalogText);
    }
    if (received < 0 || strncmp(storeCatalogText, "MAIZOSTORE1\n", 12)) {
        snprintf(storeStatus, sizeof(storeStatus), "HTTPS indisponivel ou catalogo invalido.");
        return;
    }
    line = strchr(storeCatalogText, '\n');
    if (!line)
        return;
    line++;
    while (*line) {
        char *end = strchr(line, '\n');
        char *fields[7];
        int field = 0;
        if (!end)
            break;
        *end = '\0';
        fields[field++] = line;
        for (char *p = line; *p && field < 7; p++)
            if (*p == '|') {
                *p = '\0';
                fields[field++] = p + 1;
            }
        if (field == 7) {
            for (int i = 0; i < STORE_ITEMS; i++)
                if (!strcmp(fields[0], storeApps[i].id) &&
                    strtoul(fields[5], NULL, 10) == storeApps[i].bytes &&
                    !strcmp(fields[6], storeApps[i].hash))
                    storeOnline[i] = 1;
        }
        line = end + 1;
    }
    for (int i = 0; i < STORE_ITEMS; i++)
        available += !!storeOnline[i];
    snprintf(storeStatus, sizeof(storeStatus), "%d de %d ELFs online / HTTPS validado", available, STORE_ITEMS);
}

static int storeInstalled(int index)
{
    char path[128];
    iox_stat_t st;
    snprintf(path, sizeof(path), "mass0:/APPS/%s/BOOT.ELF", storeApps[index].id);
    return fileXioGetStat(path, &st) >= 0 && st.size == storeApps[index].bytes;
}

static void storeScanInstalled(void)
{
    memset(storeInstalledMask, 0, sizeof(storeInstalledMask));
    for (int i = 0; i < STORE_ITEMS; i++)
        if (storeInstalled(i))
            storeInstalledMask[i] = 1;
}

static void storeDraw(int selected, int downloading)
{
    int height = gTheme->usedHeight;
    rmStartFrame();
    rmDrawRect(0, 0, 640, height, MAIZO_BLACK);
    maizoDrawBrand();
    maizoDrawPanel(26, 78, 588, height - 133, 0);
    fntRenderString(gTheme->fonts[0], 42, 89, ALIGN_NONE, 560, 29,
                    _l(_STR_MAIZO_STORE_TITLE), MAIZO_BRIGHT);
    fntRenderString(gTheme->fonts[0], 42, 119, ALIGN_NONE, 552, 22,
                    storeStatus, MAIZO_MUTED);
    if (downloading) {
        char progress[100];
        int back = gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE;
        snprintf(progress, sizeof(progress), _l(_STR_MAIZO_STORE_DOWNLOADING),
                 storeProgressBytes / 1024, storeProgressTotal / 1024,
                 _l(back == KEY_CIRCLE ? _STR_CIRCLE : _STR_CROSS));
        maizoDrawPanel(42, 174, 556, 110, 1);
        fntRenderString(gTheme->fonts[0], 52, 196, ALIGN_NONE, 520, 30,
                        progress, MAIZO_TEXT);
        if (storeProgressTotal)
            rmDrawRect(53, 245, (u64)storeProgressBytes * 520 / storeProgressTotal, 10, MAIZO_ACCENT);
    } else {
        int visible = (height - 205) / 49;
        if (visible < 2)
            visible = 2;
        if (visible > 7)
            visible = 7;
        int first = (selected / visible) * visible;
        int last = first + visible;
        if (last > STORE_ITEMS)
            last = STORE_ITEMS;
        for (int i = first; i < last; i++) {
            const store_app_t *app = &storeApps[i];
            char status[48];
            int y = 151 + (i - first) * 49;
            if (i == selected)
                rmDrawRect(36, y, 566, 53, MAIZO_CARD);
            snprintf(status, sizeof(status), "%s", storeInstalledMask[i] ? _l(_STR_MAIZO_STORE_INSTALLED) : storeOnline[i] ? _l(_STR_MAIZO_STORE_AVAILABLE) :
                                                                                                                             _l(_STR_MAIZO_STORE_OFFLINE));
            fntRenderString(gTheme->fonts[0], 46, y + 4, ALIGN_NONE, 380, 24,
                            app->title, i == selected ? MAIZO_BRIGHT : MAIZO_TEXT);
            fntRenderString(gTheme->fonts[0], 46, y + 27, ALIGN_NONE, 410, 19,
                            app->summary, MAIZO_MUTED);
            fntRenderString(gTheme->fonts[0], 473, y + 12, ALIGN_NONE, 113, 20,
                            status, storeOnline[i] ? MAIZO_SUCCESS : MAIZO_MUTED);
        }
        {
            char credit[180];
            const store_app_t *app = &storeApps[selected];
            snprintf(credit, sizeof(credit), "%d/%d  Autor: %.75s  |  %.55s",
                     selected + 1, STORE_ITEMS, app->credits, app->license);
            fntRenderString(gTheme->fonts[0], 42, height - 70, ALIGN_NONE, 548, 19,
                            credit, MAIZO_MUTED);
        }
    }
    {
        char controls[192];
        if (downloading)
            snprintf(controls, sizeof(controls), "%s: %s", _l(_STR_CANCEL),
                     _l((gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE) == KEY_CIRCLE ?
                            _STR_CIRCLE :
                            _STR_CROSS));
        else
            snprintf(controls, sizeof(controls), _l(_STR_MAIZO_STORE_INSTALL),
                     _l(gSelectButton == KEY_CIRCLE ? _STR_CIRCLE : _STR_CROSS),
                     _l(gSelectButton == KEY_CIRCLE ? _STR_CROSS : _STR_CIRCLE));
        fntRenderString(gTheme->fonts[0], 320, height - 37, ALIGN_CENTER, 618, 26,
                        controls, MAIZO_MUTED);
    }
    guiDrawControllerNotification();
    rmEndFrame();
}

static int storeDownload(int index)
{
    const store_app_t *app = &storeApps[index];
    maizo_sha256_t sha;
    unsigned char buf[4096];
    char directory[128], path[148], tmp[148], backup[148], configPath[148], uri[96], hex[65];
    int expected = 0, fd = -1, total = 0, ok = 0, wasInstalled, movedOld = 0;
    store_http_t http;
    int firstBytes = 0;
    unsigned char signature[4];
    iox_stat_t st;
    if (!storeOnline[index] || !gEnableWrite) {
        guiMsgBox("Download indisponivel ou gravacao desativada.", 0, NULL);
        return 0;
    }
    snprintf(uri, sizeof(uri), "/v1/apps/%s.elf", app->id);
    guiRenderTextScreen("MAIZO Store: preparando download verificado...");
    memset(&http, 0, sizeof(http));
    if (!storeHttpOpen(uri, &http, &expected) ||
        (expected >= 0 && (unsigned int)expected != app->bytes)) {
        if (http.tls)
            maizoStoreTlsClose(http.tls);
        guiMsgBox("Arquivo remoto indisponivel ou tamanho inesperado.", 0, NULL);
        return 0;
    }
    expected = app->bytes;

    snprintf(directory, sizeof(directory), "mass0:/APPS/%s", app->id);
    snprintf(path, sizeof(path), "%s/BOOT.ELF", directory);
    snprintf(tmp, sizeof(tmp), "%s/DOWNLOAD.PART", directory);
    snprintf(backup, sizeof(backup), "%s/BOOT.BAK", directory);
    snprintf(configPath, sizeof(configPath), "%s/title.cfg", directory);
    fileXioMkdir("mass0:/APPS", 0777);
    fileXioMkdir(directory, 0777);
    fileXioRemove(tmp);
    fd = fileXioOpen(tmp, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        maizoStoreTlsClose(http.tls);
        guiMsgBox("USB mass0 indisponivel ou sem espaco/gravadacao.", 0, NULL);
        return 0;
    }
    storeProgressTotal = expected;
    storeProgressBytes = 0;
    maizo_sha256_init(&sha);
    while (total < expected) {
        int left = expected - total;
        int got, off = 0;
        if (left > (int)sizeof(buf))
            left = sizeof(buf);
        got = storeHttpRead(&http, buf, left);
        if (got <= 0)
            break;
        /* TCP is a stream: the ELF signature may span multiple packets. */
        for (int i = 0; i < got && firstBytes < 4; i++)
            signature[firstBytes++] = buf[i];
        while (off < got) {
            int written = fileXioWrite(fd, buf + off, got - off);
            if (written <= 0)
                break;
            off += written;
        }
        if (off != got)
            break;
        maizo_sha256_update(&sha, buf, got);
        total += got;
        storeProgressBytes = total;
        if (!(total % (32 * 1024)) || total == expected) {
            storeDraw(index, 1);
            readPads();
            if (getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE))
                break;
        }
    }
    if (total == expected) {
        unsigned char extra;
        if (storeHttpRead(&http, &extra, 1) != 0)
            total = -1;
    }
    fileXioClose(fd);
    maizoStoreTlsClose(http.tls);
    maizo_sha256_final(&sha, hex);
    if (firstBytes != 4 || memcmp(signature, "\177ELF", 4) ||
        total != expected || strcmp(hex, app->hash)) {
        fileXioRemove(tmp);
        guiMsgBox("Cancelado, incompleto ou SHA-256 divergente. Nada foi instalado.", 0, NULL);
        return 0;
    }
    wasInstalled = fileXioGetStat(path, &st) >= 0;
    /* If interrupted during an earlier update, never destroy the previous
     * backup automatically. The file manager can restore it explicitly. */
    if (fileXioGetStat(backup, &st) >= 0) {
        fileXioRemove(tmp);
        guiMsgBox("BOOT.BAK encontrado. Restaure-o no gerenciador antes de atualizar.", 0, NULL);
        return 0;
    }
    if (wasInstalled) {
        if (fileXioRename(path, backup) < 0) {
            fileXioRemove(tmp);
            guiMsgBox("Falha ao preservar a versao existente.", 0, NULL);
            return 0;
        }
        movedOld = 1;
    }
    if (fileXioRename(tmp, path) < 0) {
        if (movedOld)
            fileXioRename(backup, path);
        fileXioRemove(tmp);
        guiMsgBox("Falha ao concluir a instalacao no USB.", 0, NULL);
        return 0;
    }
    /* Preserve user-modified metadata when updating. A new app needs one
     * valid title.cfg so the existing OPL APPS scanner discovers its ELF. */
    if (wasInstalled && fileXioGetStat(configPath, &st) >= 0)
        ok = 1;
    else {
        char metadata[192];
        int len = snprintf(metadata, sizeof(metadata), "title=%s\nboot=BOOT.ELF\n",
                           app->title);
        int out = fileXioOpen(configPath, O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (out >= 0) {
            int wrote = len > 0 && len < (int)sizeof(metadata) &&
                        storeWriteExact(out, metadata, len);
            int closed = fileXioClose(out);
            ok = wrote && closed >= 0;
            if (!ok)
                fileXioRemove(configPath);
        }
    }
    if (!ok) {
        /* Restore an existing app if we fail to create the OPL metadata. */
        fileXioRemove(path);
        if (movedOld)
            fileXioRename(backup, path);
        guiMsgBox("Nao foi possivel gravar title.cfg; instalacao revertida.", 0, NULL);
        return 0;
    }
    if (movedOld)
        fileXioRemove(backup);
    storeScanInstalled();
    menuDashboardInvalidate();
    guiMsgBox("Homebrew instalado em mass0:/APPS. Atualize a biblioteca.", 0, NULL);
    return 1;
}

void maizoStoreOpen(void)
{
    int selected = 0, back = gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE;
    int armed = 0;
    storeReadConfig();
    storeScanInstalled();
    memset(storeOnline, 0, sizeof(storeOnline));
    if (storeHostValid(storeHost))
        storeRefresh();
    else
        snprintf(storeStatus, sizeof(storeStatus), "Pressione TRIANGULO para configurar host/porta.");
    ioBlockOps(1);
    for (;;) {
        storeDraw(selected, 0);
        readPads();
        if (!getKeyPressed(back))
            armed = 1;
        if (getKey(KEY_UP) && selected > 0)
            selected--;
        else if (getKey(KEY_DOWN) && selected < STORE_ITEMS - 1)
            selected++;
        else if (getKeyOn(KEY_L1))
            selected = selected >= 5 ? selected - 5 : 0;
        else if (getKeyOn(KEY_R1))
            selected = selected + 5 < STORE_ITEMS ? selected + 5 : STORE_ITEMS - 1;
        else if (getKeyOn(KEY_TRIANGLE)) {
            ioBlockOps(0);
            storeSetServer();
            storeRefresh();
            ioBlockOps(1);
        } else if (getKeyOn(KEY_SQUARE)) {
            ioBlockOps(0);
            storeRefresh();
            ioBlockOps(1);
        } else if (getKeyOn(gSelectButton) && storeOnline[selected]) {
            if (strstr(storeApps[selected].summary, "REQUER") &&
                !guiMsgBox("ATENCAO: este ELF precisa de arquivos extras nao incluidos. Continuar?", 1, NULL))
                continue;
            if (guiMsgBox(storeInstalledMask[selected] ?
                              "Atualizar este homebrew? O arquivo antigo sera preservado durante a troca." :
                              "Instalar este homebrew gratuito em mass0:/APPS?",
                          1, NULL))
                storeDownload(selected);
        } else if (armed && getKeyOn(back)) {
            break;
        }
    }
    ioBlockOps(0);
}
