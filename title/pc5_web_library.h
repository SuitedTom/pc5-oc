/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included after pc5_web_phone.h. Reuses one bounded upload and the existing
 * import workers. Game and media kind are locked before its upload starts. */
static int appearance_uploading;
static int appearance_claim(void)
{
    pthread_mutex_lock(&web.lock);
    int busy = appearance_uploading;
    if (!busy) appearance_uploading = 1;
    pthread_mutex_unlock(&web.lock); return busy;
}
static void appearance_release(void)
{
    pthread_mutex_lock(&web.lock); appearance_uploading = 0; pthread_mutex_unlock(&web.lock);
}
int pc5_web_appearance_begin(char *url, size_t size)
{
    if (pc5_web_phone_begin(PC5_PHONE_COVER, "Library appearance", url, size)) return -1;
    pthread_mutex_lock(&web.lock);
    phone.manager = 1; phone.target[0] = 0; phone.last_result = 0;
    int bad = pc5_format(url, size, "http://%s/appearance/%s", web.address, phone.token);
    pthread_mutex_unlock(&web.lock);
    if (bad) pc5_web_phone_end();
    return bad;
}
int pc5_web_appearance_target(char *id, size_t size, int *kind)
{
    pthread_mutex_lock(&web.lock);
    int ok = phone.manager && phone.ready == 2;
    if (ok) { pc5_copy(id, size, phone.target); *kind = phone.kind; }
    pthread_mutex_unlock(&web.lock); return ok;
}
void pc5_web_appearance_finish(int success)
{
    pthread_mutex_lock(&web.lock);
    if (phone.manager && phone.ready == 2) {
        phone.ready = 0; phone.last_result = success ? 1 : -1; phone.path[0] = 0;
        phone.expires = now_ms() + 10 * 60 * 1000;
    }
    pthread_mutex_unlock(&web.lock);
}
/* A game's id as the page sends it, for an upload or its cover. */
static int appearance_id(const char *id)
{
    for (const char *p = id; *p; ++p) if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_')) return 0;
    return *id != 0;
}
/* The library's game id, one PC5 installed (the page lists no other); 0 when there is none. */
static int appearance_game(const char *id, Pc5Game *game)
{
    Pc5Library *l = pc5_alloc(sizeof(*l));
    if (!l) return 0;
    pc5_library_load(web.root, l);
    int at = pc5_library_find(l, id), ok = at >= 0 && l->games[at].pc5 && l->games[at].prefix[0] && strcmp(l->games[at].prefix, "default");
    if (ok) *game = l->games[at];
    pc5_free(l); return ok;
}
static void appearance_answer(Conn *c, const char *rest)
{
    char token[33]; size_t length = strlen(rest);
    if (length < 32 || (rest[32] && rest[32] != '/')) { phone_reply(c, 404, "Expired appearance link"); return; }
    memcpy(token, rest, 32); token[32] = 0;
    pthread_mutex_lock(&web.lock); int manager = phone.manager; pthread_mutex_unlock(&web.lock);
    if (!manager || !phone_alive(token)) { phone_reply(c, 404, "Expired appearance link. Open a new QR code."); return; }
    const char *route = rest + 32;
    if (!*route && !strcmp(c->method, "GET")) {
        Pc5Buf page = { 0 };
        for (int i = 0; pc5_web_library_page[i]; ++i) pc5_buf_puts(&page, pc5_web_library_page[i]);
        if (page.data) phone_respond_page(c, (const char *)page.data, page.len);
        else phone_reply(c, 500, "Out of memory");
        pc5_buf_free(&page); return;
    }
    if (!strcmp(route, "/status") && !strcmp(c->method, "GET")) {
        Pc5Buf b = { 0 }; pthread_mutex_lock(&web.lock);
        pc5_buf_printf(&b, "{\"processing\":%s,\"ready\":%s,\"result\":%d}", phone.ready == 2 ? "true" : "false", phone.ready == 1 ? "true" : "false", phone.last_result);
        pthread_mutex_unlock(&web.lock); respond_buf(c, &b); return;
    }
    if (!strcmp(route, "/games") && !strcmp(c->method, "GET")) {
        Pc5Library *l = pc5_alloc(sizeof(*l)); Pc5Buf b = { 0 };
        if (!l) { phone_reply(c, 500, "Out of memory"); return; }
        pc5_library_load(web.root, l); pc5_buf_puts(&b, "["); int n = 0;
        for (int i = 0; i < l->count; ++i) {
            const Pc5Game *g = &l->games[i];
            if (!g->pc5 || !g->prefix[0] || !strcmp(g->prefix, "default")) continue;
            pc5_buf_puts(&b, n++ ? ",{\"id\":" : "{\"id\":"); json_string(&b, g->id);
            pc5_buf_puts(&b, ",\"title\":"); json_string(&b, g->title); pc5_buf_puts(&b, "}");
        }
        pc5_buf_puts(&b, "]"); pc5_free(l); respond_buf(c, &b); return;
    }
    if (!strncmp(route, "/cover/", 7) && !strcmp(c->method, "GET")) {
        Pc5Game game; Pc5Buf b = { 0 };
        if (strlen(route + 7) >= PC5_ID || !appearance_id(route + 7)) phone_reply(c, 400, "Invalid game");
        else if (!appearance_game(route + 7, &game) || game_cover(&game, &b)) phone_reply(c, 404, "No cover kept for this game");
        else respond(c, 200, "image/jpeg", b.data, b.len);
        pc5_buf_free(&b); return;
    }
    if (!strncmp(route, "/upload/", 8) && !strcmp(c->method, "PUT")) {
        const char *id = route + 8, *slash = strchr(id, '/');
        if (!slash || slash - id < 1 || slash - id >= PC5_ID || slash[1] < '0' || slash[1] > '6' || slash[1] == '5' || slash[2] != '.') { phone_reply(c, 400, "Invalid game or media type"); return; }
        char selected[PC5_ID]; memcpy(selected, id, (size_t)(slash - id)); selected[slash - id] = 0;
        if (!appearance_id(selected)) { phone_reply(c, 400, "Invalid game"); return; }
        int kind = slash[1] - '0';
        if (!phone_extension(kind, slash + 1)) { phone_reply(c, 400, "Unsupported media extension"); return; }
        if (appearance_claim()) { phone_reply(c, 409, "An upload is already in progress"); return; }
        Pc5Game game;
        if (!appearance_game(selected, &game)) { appearance_release(); phone_reply(c, 404, "The selected game is no longer available"); return; }
        pthread_mutex_lock(&web.lock);
        int ready = !phone.busy && !phone.ready && phone.active && phone.manager && !strcmp(token, phone.token);
        if (ready) { phone.kind = kind; phone.last_result = 0; pc5_copy(phone.target, sizeof(phone.target), selected); pc5_copy(phone.game, sizeof(phone.game), game.title); }
        pthread_mutex_unlock(&web.lock);
        if (!ready) { appearance_release(); phone_reply(c, 409, "PC5 is still validating the previous file"); return; }
        char upload[64]; pc5_format(upload, sizeof(upload), "%s/upload%s", token, slash + 2);
        phone_answer(c, upload); appearance_release(); return;
    }
    phone_reply(c, 404, "Not an appearance action");
}
