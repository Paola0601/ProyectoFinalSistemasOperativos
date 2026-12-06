#include "web_view.h"
#include "keyboard.h"
#include "local_download.h"
#include "net_http.h"
#include "ramfs.h"
#include "serial.h"
#include "string.h"
#include "web_document.h"

enum { HISTORY_SIZE = 8, VIEW_TOP = 73, VIEW_FOOT = 21, ROW = 11, CELL = 6, LEFT = 10,
       BAR = 8, THUMB = 14 };
enum edit_field { EDIT_NONE, EDIT_URL, EDIT_SAVE };

#define TEXT 0xe7e8df
#define MUTED 0xa9bdce
#define LINK 0xa0e6eb
#define GOLD 0xffd590

static struct {
    struct web_document doc;
    uint8_t body[WEB_BODY_SIZE];
    char address[WEB_URL_SIZE], current[WEB_URL_SIZE], request[WEB_URL_SIZE];
    char history[HISTORY_SIZE][WEB_URL_SIZE];
    char message[96], edit[WEB_URL_SIZE];
    uint16_t lines[WEB_BODY_SIZE + 1];
    size_t length, caret;
    unsigned total, top, page, columns, used, index, link;
    enum edit_field field;
    enum http_phase progress;
    unsigned overflow;
    int replace, loading, destination;
} web;

static void change_message(const char* text)
{
    size_t size = strlen(text);
    if (size >= sizeof(web.message)) size = sizeof(web.message) - 1;
    memcpy(web.message, text, size);
    web.message[size] = 0;
}

static void notify(const char* text)
{
    change_message(text);
    serial_write("[web] ");
    serial_write(web.message);
    serial_putc('\n');
}

void web_init(void)
{
    memset(&web, 0, sizeof(web));
    change_message("Escribe una direccion HTTP. Ctrl+L edita la barra.");
}

void web_close(void)
{
    if (web.loading) {
        net_http_cancel();
        web.loading = 0;
        change_message("Carga cancelada");
    }
    web.field = EDIT_NONE;
}

static void open_request(const char* target, const char* base, int position)
{
    char url[WEB_URL_SIZE];
    const char* error = web_url_resolve(base, target, url);
    struct web_url parsed;
    if (!error) error = web_url_parse(url, &parsed);
    web.field = EDIT_NONE;
    if (web.loading) web_close();
    if (error) { notify(error); return; }
    memcpy(web.address, url, strlen(url) + 1);
    if (parsed.https) { notify("HTTPS requiere TLS y validar el certificado"); return; }
    error = net_http_start(parsed.host, parsed.port, parsed.path, web.body, sizeof(web.body));
    if (error) { notify(error); return; }
    memcpy(web.request, url, strlen(url) + 1);
    web.destination = position;
    web.loading = 1;
    web.progress = HTTP_IDLE;
    change_message("Preparando la conexion");
}

static void edit_begin(enum edit_field field)
{
    web.field = field;
    web.length = field == EDIT_URL ? strlen(web.address) : 0;
    memcpy(web.edit, web.address, web.length);
    web.edit[web.length] = 0;
    web.caret = web.length;
    web.replace = field == EDIT_URL;
    web.overflow = 0;
    change_message(field == EDIT_URL ? "Enter abre la direccion. Esc cancela." :
                   "Elige un nombre .txt para guardar el texto. Esc cancela.");
}

static void save_begin(void)
{
    if (web.loading) { change_message("Espera a que termine la carga"); return; }
    if (!*web.current) { change_message("Abre una pagina antes de guardar"); return; }
    if (web.doc.size > ramfs_data_limit()) {
        change_message("La pagina supera la capacidad de una nota RAMFS");
        return;
    }
    edit_begin(EDIT_SAVE);
}

static void save(void)
{
    const char* error = download_destination(web.edit);
    if (!error) error = download_save(web.edit, web.doc.text, web.doc.size);
    if (!error) web.field = EDIT_NONE;
    notify(error ? error : "Nota guardada en disco");
}

static unsigned max_top(void)
{
    return web.total > web.page ? web.total - web.page : 0;
}

void web_scroll(int rows)
{
    int target = (int)web.top + rows;
    unsigned limit = max_top();
    web.top = target < 0 ? 0 : (unsigned)target > limit ? limit : (unsigned)target;
}

void web_drag_scroll(int y)
{
    int range = (int)(web.page * ROW) - THUMB;
    int at = y - VIEW_TOP - THUMB / 2;
    if (range <= 0) return;
    if (at < 0) at = 0;
    if (at > range) at = range;
    web.top = (unsigned)at * max_top() / (unsigned)range;
}

static void follow(unsigned number)
{
    if (!number || number > web.doc.link_count || !*web.current) return;
    open_request(web.doc.links[number - 1], web.current, -1);
}

static void go_history(int delta)
{
    int target = (int)web.index + delta;
    if (target < 0 || target >= (int)web.used) return;
    open_request(web.history[target], 0, target);
}

static void edit_key(int key)
{
    if (key == '\n') {
        if (web.overflow) { change_message("Entrada demasiado larga. Borra o cancela."); return; }
        if (web.field == EDIT_URL) open_request(web.edit, 0, -1);
        else save();
        return;
    }
    if (key == KEY_LEFT && web.caret) { --web.caret; web.replace = 0; return; }
    if (key == KEY_RIGHT && web.caret < web.length) { ++web.caret; web.replace = 0; return; }
    if (key == KEY_HOME || key == KEY_END) {
        web.caret = key == KEY_HOME ? 0 : web.length;
        web.replace = 0;
        return;
    }
    if (key != '\b' && (key < 32 || key > 126)) return;
    if (web.replace) { web.length = web.caret = 0; web.edit[0] = 0; web.replace = 0; }
    /* Desplazar también el terminador para permitir edición en medio. */
    if (key == '\b') {
        if (web.overflow) {
            if (!--web.overflow) change_message("Enter confirma. Esc cancela.");
            return;
        }
        if (!web.caret) return;
        --web.caret;
        --web.length;
        for (size_t i = web.caret; i <= web.length; ++i) web.edit[i] = web.edit[i + 1];
        return;
    }
    size_t max = web.field == EDIT_SAVE ? RAMFS_NAME_MAX : WEB_URL_SIZE - 1;
    if (web.length == max) {
        if (web.overflow != (unsigned)-1) ++web.overflow;
        change_message(web.field == EDIT_SAVE ? "Nombre demasiado largo" : "Direccion demasiado larga");
        return;
    }
    if (web.overflow) return;
    for (size_t i = web.length + 1; i > web.caret; --i) web.edit[i] = web.edit[i - 1];
    web.edit[web.caret++] = key;
    ++web.length;
}

static void select_next_link(void)
{
    if (!web.doc.link_count) return;
    web.link = web.link % web.doc.link_count + 1;
    for (unsigned row = 0; row < web.total; ++row) {
        for (unsigned col = web.lines[row]; col < web.lines[row + 1]; ++col) {
            if ((web.doc.mark[col] & ~WEB_HEADING) != web.link) continue;
            if (row < web.top || row >= web.top + web.page) {
                unsigned limit = max_top();
                web.top = row < limit ? row : limit;
            }
            return;
        }
    }
}

void web_key(int key)
{
    if (key == KEY_ADDRESS) { edit_begin(EDIT_URL); return; }
    if (key == KEY_SAVE) { save_begin(); return; }
    if (key == '\t') { web.field = EDIT_NONE; select_next_link(); return; }
    if (key == KEY_PAGE_UP || key == KEY_PAGE_DOWN) {
        int step = web.page > 1 ? (int)web.page - 1 : 1;
        web_scroll(key == KEY_PAGE_UP ? -step : step);
        return;
    }
    if (web.field != EDIT_NONE) { edit_key(key); return; }
    if (key == KEY_UP || key == KEY_SCROLL_UP) web_scroll(-1);
    else if (key == KEY_DOWN || key == KEY_SCROLL_DOWN) web_scroll(1);
    else if (key == KEY_HOME) web.top = 0;
    else if (key == KEY_END) web.top = max_top();
    else if (key == KEY_WEB_RELOAD && *web.current) go_history(0);
    else if (key == '\n') {
        if (web.link) follow(web.link);
        else edit_begin(EDIT_URL);
    }
}

int web_escape(void)
{
    if (web.field != EDIT_NONE) {
        web.field = EDIT_NONE;
        change_message("Edicion cancelada");
        return 1;
    }
    if (!web.loading) return 0;
    web_close();
    return 1;
}

static void page_error(const struct http_result* result)
{
    char status[] = "HTTP 000";
    if (result->status >= 100 && result->status <= 999 && result->status != 200) {
        for (unsigned n = 0, code = result->status; n < 3; ++n, code /= 10)
            status[7 - n] = '0' + code % 10;
        notify(status);
    } else notify(result->error);
}

static void install_page(const struct http_result* result)
{
    if (result->type == HTTP_OTHER) { notify("Este tipo de pagina no se puede mostrar"); return; }
    web_document_parse(&web.doc, web.body, result->size, result->type == HTTP_HTML);
    memcpy(web.current, web.request, strlen(web.request) + 1);
    web.link = web.top = 0;
    web.columns = 0;
    int dropped = 0;
    if (web.destination >= 0) web.index = web.destination;
    else if (!web.used || strcmp(web.history[web.index], web.current)) {
        web.used = web.used ? web.index + 1 : 0;
        if (web.used == HISTORY_SIZE) {
            for (unsigned i = 1; i < HISTORY_SIZE; ++i)
                memcpy(web.history[i - 1], web.history[i], WEB_URL_SIZE);
            --web.used;
            dropped = 1;
        }
        web.index = web.used++;
        memcpy(web.history[web.index], web.current, strlen(web.current) + 1);
    }
    /* Registramos la salida de la demo sin imprimir contenido ni URL en COM1. */
    serial_write("[web] pagina lista\n");
    change_message(web.doc.truncated ? "Limite de texto o enlaces alcanzado" :
                   dropped ? "Pagina lista. Historial conserva 8 direcciones." :
                   "Pagina lista. Tab elige enlaces y Enter los abre.");
}

void web_step(void)
{
    if (!web.loading) return;
    const struct http_result* result = net_http_step();
    if (result->phase == web.progress) return;
    web.progress = result->phase;
    switch (result->phase) {
    case HTTP_DNS: notify("Resolviendo DNS"); break;
    case HTTP_ROUTE: notify("Buscando la ruta IPv4"); break;
    case HTTP_CONNECT: notify("Conectando por TCP"); break;
    case HTTP_RECEIVE: notify("Recibiendo pagina HTTP"); break;
    case HTTP_DONE: web.loading = 0; install_page(result); break;
    case HTTP_FAILED: web.loading = 0; page_error(result); break;
    default: break;
    }
}

static void measure(unsigned columns)
{
    if (columns == web.columns) return;
    web.columns = columns;
    web.total = 0;
    size_t at = 0;
    while (at < web.doc.size) {
        web.lines[web.total++] = at;
        size_t start = at, gap = 0;
        while (at < web.doc.size && web.doc.text[at] != '\n' && at - start < columns) {
            if (web.doc.text[at] == ' ' && at != start) gap = at + 1;
            ++at;
        }
        if (at < web.doc.size && web.doc.text[at] == '\n') ++at;
        else if (at < web.doc.size && gap) at = gap;
    }
    web.lines[web.total] = web.doc.size;
}

static void label(struct surface s, int x, int y, const char* text, uint32_t color)
{
    /* Recorte de rótulos según el espacio disponible, sin alterar el texto original. */
    char line[FB_WIDTH / CELL + 1];
    size_t limit = (s.width - x) / CELL, count = strlen(text);
    if (count > limit) count = limit;
    memcpy(line, text, count);
    line[count] = 0;
    surface_text(s, x, y, line, 1, color);
}

struct action { int left, width; const char* text; };
static const struct action actions[] = {
    {7, 51, "Atras"}, {63, 66, "Adelante"}, {134, 68, "Recargar"}, {207, 62, "Guardar"}
};

static int enabled(unsigned button)
{
    if (button == 0) return web.used && web.index > 0;
    if (button == 1) return web.used && web.index + 1 < web.used;
    return *web.current != 0;
}

static void toolbar(struct surface s)
{
    surface_fill(s, 0, 0, s.width, 68, 0x162b36);
    for (unsigned i = 0; i < sizeof(actions) / sizeof(*actions); ++i) {
        const struct action* a = &actions[i];
        int available = enabled(i);
        surface_fill(s, a->left, 5, a->width, 17, available ? 0x31526a : 0x203946);
        label(s, a->left + 6, 11, a->text, available ? TEXT : MUTED);
    }
    surface_fill(s, 7, 28, s.width - 14, 19, web.field ? 0x27485d : 0x0c1b24);
    label(s, LEFT, 34, web.field == EDIT_SAVE ? "Guardar" : "URL", LINK);
    const char* show = web.field != EDIT_NONE ? web.edit : *web.address ? web.address : "http://";
    unsigned length = strlen(show), space = (s.width - 77) / CELL;
    unsigned offset = 0;
    if (web.field && web.caret >= space) offset = web.caret - space + 1;
    char shown[WEB_URL_SIZE];
    unsigned count = length - offset < space ? length - offset : space;
    memcpy(shown, show + offset, count);
    shown[count] = 0;
    label(s, 63, 34, shown, TEXT);
    if (web.field) surface_fill(s, 63 + ((int)web.caret - (int)offset) * CELL, 43, 5, 1, LINK);
    if (*web.doc.title) label(s, LEFT, 55, web.doc.title, GOLD);
}

static void glyph(struct surface s, int x, int y, char c, unsigned mark)
{
    unsigned link = mark & ~WEB_HEADING;
    if (link && link == web.link) surface_fill(s, x, y - 1, CELL, ROW, 0x295574);
    char letter[] = {c, 0};
    surface_text(s, x, y, letter, 1, link ? LINK : mark & WEB_HEADING ? GOLD : TEXT);
    if (link && c != ' ') surface_fill(s, x, y + 8, CELL, 1, 0x4e9fa9);
}

void web_draw(struct surface s)
{
    surface_fill(s, 0, 0, s.width, s.height, 0x0e1b23);
    toolbar(s);
    measure((s.width - LEFT - BAR - 6) / CELL);
    web.page = (s.height - VIEW_TOP - VIEW_FOOT) / ROW;
    if (web.top > max_top()) web.top = max_top();
    for (unsigned row = 0; row < web.page && web.top + row < web.total; ++row) {
        unsigned start = web.lines[web.top + row], end = web.lines[web.top + row + 1];
        for (unsigned at = start; at < end && web.doc.text[at] != '\n'; ++at)
            glyph(s, LEFT + (at - start) * CELL, VIEW_TOP + row * ROW, web.doc.text[at], web.doc.mark[at]);
    }
    if (max_top()) {
        int rail = (int)web.page * ROW;
        int pos = (rail - THUMB) * web.top / max_top();
        surface_fill(s, s.width - BAR, VIEW_TOP, BAR, rail, 0x233d4e);
        surface_fill(s, s.width - BAR + 1, VIEW_TOP + pos, BAR - 1, THUMB, 0x68aaba);
    }
    surface_fill(s, 0, s.height - VIEW_FOOT, s.width, VIEW_FOOT, 0x1d3542);
    label(s, LEFT, s.height - 13, web.message, MUTED);
}

int web_click(int width, int x, int y)
{
    if (y >= 5 && y < 22) {
        for (unsigned i = 0; i < sizeof(actions) / sizeof(*actions); ++i) {
            const struct action* a = &actions[i];
            if (x < a->left || x >= a->left + a->width || !enabled(i)) continue;
            if (i == 3) save_begin();
            else go_history(i == 0 ? -1 : i == 1 ? 1 : 0);
            break;
        }
        return 0;
    }
    if (y >= 28 && y <= 47) { edit_begin(EDIT_URL); return 0; }
    if (y < VIEW_TOP || (unsigned)(y - VIEW_TOP) >= web.page * ROW) return 0;
    if (x >= width - BAR && max_top()) { web_drag_scroll(y); return 1; }
    web.field = EDIT_NONE;
    unsigned row = web.top + (y - VIEW_TOP) / ROW;
    if (row < web.total && x >= LEFT) {
        unsigned at = web.lines[row] + (x - LEFT) / CELL;
        if (at < web.lines[row + 1]) follow(web.doc.mark[at] & ~WEB_HEADING);
    }
    return 0;
}
