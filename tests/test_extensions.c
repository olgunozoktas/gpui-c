#include "gpui/gpui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); abort(); } } while (0)

typedef struct {
    int inits;
    int frames;
    int events;
    int shutdowns;
} mock_plugin_state_t;

static gpui_status_t on_p_init(const gpui_plugin_host_t *host, void *ctx) {
    CHECK(host->abi_version == GPUI_PLUGIN_ABI_VERSION);
    ((mock_plugin_state_t *)ctx)->inits++;
    return GPUI_OK;
}
static void on_p_frame(const gpui_plugin_host_t *host, double dt, uint64_t fid, void *ctx) {
    (void)host; (void)dt; (void)fid;
    ((mock_plugin_state_t *)ctx)->frames++;
}
static bool on_p_event(const gpui_plugin_host_t *host, const gpui_event_t *ev, void *ctx) {
    (void)host;
    if (ev->kind == GPUI_EVENT_KEY_DOWN) {
        ((mock_plugin_state_t *)ctx)->events++;
        return true;
    }
    return false;
}
static void on_p_shutdown(const gpui_plugin_host_t *host, void *ctx) {
    (void)host;
    ((mock_plugin_state_t *)ctx)->shutdowns++;
}

int main(void) {
    /* 1. gpui_strbuf_t tests */
    char buf[256];
    gpui_strbuf_t sb;
    gpui_sb_init(&sb, buf, sizeof(buf));
    gpui_sb_lit(&sb, "<div id=\"n");
    gpui_sb_u32(&sb, 42U);
    gpui_sb_lit(&sb, "\" x=\"");
    gpui_sb_f32_1(&sb, 12.5f);
    gpui_sb_lit(&sb, "\" y=\"");
    gpui_sb_f32_0(&sb, -7.2f);
    gpui_sb_lit(&sb, "\" bg=\"");
    gpui_sb_css_rgba(&sb, 0x0EA5E9FFU);
    gpui_sb_lit(&sb, "\">");
    gpui_sb_html_esc(&sb, "A < B & \"C\"");
    gpui_sb_lit(&sb, "</div>");
    CHECK(!sb.truncated);
    CHECK(strcmp(buf, "<div id=\"n42\" x=\"12.5\" y=\"-7\" bg=\"#0ea5e9\">A &lt; B &amp; &quot;C&quot;</div>") == 0);

    /* Truncation safety */
    char tiny[8];
    gpui_sb_init(&sb, tiny, sizeof(tiny));
    gpui_sb_lit(&sb, "0123456789ABCDEF");
    CHECK(sb.truncated);
    CHECK(strlen(tiny) == 7U);

    /* 2. gpui_plugin_registry_t tests */
    gpui_plugin_registry_t reg;
    gpui_plugin_registry_init(&reg, nullptr);

    mock_plugin_state_t st = {0};
    gpui_plugin_desc_t bad_abi = {
        .abi_version = 999U,
        .name = "bad",
        .version = "0.0.1",
    };
    CHECK(gpui_plugin_register(&reg, &bad_abi) == GPUI_ERR_INVALID_STATE);

    gpui_plugin_desc_t good = {
        .abi_version = GPUI_PLUGIN_ABI_VERSION,
        .name = "smart_guides",
        .version = "1.0.0",
        .description = "Canvas snap guides",
        .plugin_ctx = &st,
        .on_init = on_p_init,
        .on_frame = on_p_frame,
        .on_event = on_p_event,
        .on_shutdown = on_p_shutdown,
    };
    CHECK(gpui_plugin_register(&reg, &good) == GPUI_OK);
    CHECK(gpui_plugin_register(&reg, &good) == GPUI_ERR_ALREADY_EXISTS); /* duplicate rejected */
    CHECK(st.inits == 1);
    CHECK(gpui_plugin_is_enabled(&reg, "smart_guides"));

    gpui_plugin_dispatch_frame(&reg, 0.016, 1U);
    CHECK(st.frames == 1);

    gpui_event_t ev = { .kind = GPUI_EVENT_KEY_DOWN };
    CHECK(gpui_plugin_dispatch_event(&reg, &ev));
    CHECK(st.events == 1);

    CHECK(gpui_plugin_set_enabled(&reg, "smart_guides", false) == GPUI_OK);
    CHECK(!gpui_plugin_dispatch_event(&reg, &ev));
    gpui_plugin_dispatch_frame(&reg, 0.016, 2U);
    CHECK(st.frames == 1);

    gpui_plugin_registry_shutdown(&reg);
    CHECK(st.shutdowns == 1);
    CHECK(gpui_plugin_count(&reg) == 0U);

    printf("[test_extensions] PASS (strbuf + plugin registry)\n");
    return 0;
}
