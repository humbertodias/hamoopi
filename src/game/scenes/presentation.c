#include "presentation.h"
#include "build_version.h"
#include "game/sdl/platform_host.h"

static BITMAP *menu_cache = NULL;
static int cached_menu_op = -1;
static char cached_idioma[8] = "";

void clear_presentation_cache(void) {
    destroy_bitmap(menu_cache);
    menu_cache = NULL;
    cached_menu_op = -1;
    cached_idioma[0] = '\0';
}

void GameLoop_ApresentacaoMode() {
    if (timermenus == 0) {
        play_midi(bgm_apresentacao, 1);
        FadeIN = 0;
        FadeOUT = 1;
    } //bgm
    // atencao! modo Arcade desativado no momento!!! //
    /*temporario*/
    if (timermenus == 0) { menu_op = 2; }
    if (menu_op == 1) { menu_op = 2; } /*temporario*/

    if (timermenus == 15) {
        if (P[1].key_UP_pressed == 1) {
            menu_op--;
            play_sample(cursor, 255, 128, 1000, 0);
            if (menu_op < 1) { menu_op = 5; }
        }
        if (P[1].key_DOWN_pressed == 1) {
            menu_op++;
            play_sample(cursor, 255, 128, 1000, 0);
            if (menu_op > 5) { menu_op = 1; }
        }
        //if (P[1].key_START_pressed==1 && menu_op==1) { play_sample(confirm, 255, 128, 1000, 0); timermenus=0; FadeCtr=255; FadeIN=0; FadeOUT=1; menu_op=1; scene=SCENE_SELECT_CHAR; ModoHistoria=1; }
        if (P[1].key_START_pressed == 1 && menu_op == 2) {
            stop_midi();
            play_sample(confirm, 255, 128, 1000, 0);
            timermenus = 0;
            FadeCtr = 255;
            FadeIN = 0;
            FadeOUT = 1;
            menu_op = 1;
            scene = SCENE_SELECT_CHAR;
            strcpy(ChoiceP2, "");
            strcpy(P[2].Name, "");
        }
        if (P[1].key_START_pressed == 1 && menu_op == 3) {
            play_sample(confirm, 255, 128, 1000, 0);
            timermenus = 0;
            FadeCtr = 255;
            FadeIN = 0;
            FadeOUT = 1;
            menu_op = 1;
            scene = SCENE_EDIT;
        }
        if (P[1].key_START_pressed == 1 && menu_op == 4) {
            play_sample(confirm, 255, 128, 1000, 0);
            timermenus = 0;
            FadeCtr = 255;
            FadeIN = 0;
            FadeOUT = 1;
            menu_op = 1;
            scene = SCENE_OPTIONS;
            options_op = 1;
        }
        if (P[1].key_START_pressed == 1 && menu_op == 5) { sair = 1; }
        if (key[KEY_ALT] && key[KEY_F4]) { sair = 1; }
        if (key[KEY_ESC]) { sair = 1; }
    }
    strcpy(ChoiceP1, "");
    strcpy(ChoiceP2, "");
    strcpy(ChoiceBG, "");
    /* Composite glyphs over the menu background when rebuilding the cache,
     * so the antialiased edges use the actual background colors. */
    if (!menu_cache) {
        menu_cache = create_bitmap(GAME_BASE_WIDTH, GAME_BASE_HEIGHT);
        cached_menu_op = -1;
    }
    BITMAP *menu = menu_cache ? menu_cache : bufferx;
    if (!menu_cache || menu_op != cached_menu_op || strcmp(IDIOMA, cached_idioma) != 0) {
        cached_menu_op = menu_op;
        strncpy(cached_idioma, IDIOMA, sizeof(cached_idioma) - 1);
        cached_idioma[sizeof(cached_idioma) - 1] = '\0';
        if (menu_cache) {
            clear_to_color(menu_cache, makecol(255, 0, 255));
        }
        draw_sprite(menu, GAME_logo, 0, 0);
        if (menu_op >= 1 && menu_op <= 5) {
            draw_sprite(menu, spr_menu_icon, 180, 225 + 30 * (menu_op - 1));
        }

        if (strcmp(IDIOMA, "US") == 0) {
            if (platform_host_menu_text_shadows()) {
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 0, makecol(000, 000, 000), -1, "ARCADE");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 1, makecol(000, 000, 000), -1, "VERSUS");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 2, makecol(000, 000, 000), -1, "EDITOR");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 3, makecol(000, 000, 000), -1, "OPTIONS");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 4, makecol(000, 000, 000), -1, "EXIT");
            }
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 0, makecol(155, 155, 155), -1, "ARCADE");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 1, makecol(255, 255, 255), -1, "VERSUS");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 2, makecol(255, 255, 255), -1, "EDITOR");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 3, makecol(255, 255, 255), -1, "OPTIONS");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 4, makecol(255, 010, 005), -1, "EXIT");
            if (menu_op == 1)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 0, makecol(255, 170, 000), -1, "ARCADE");
            if (menu_op == 2)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 1, makecol(255, 170, 000), -1, "VERSUS");
            if (menu_op == 3)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 2, makecol(255, 170, 000), -1, "EDITOR");
            if (menu_op == 4)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 3, makecol(255, 170, 000), -1, "OPTIONS");
            if (menu_op == 5)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 4, makecol(255, 170, 000), -1, "EXIT");
        }
        if (strcmp(IDIOMA, "BR") == 0) {
            if (platform_host_menu_text_shadows()) {
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 0, makecol(000, 000, 000), -1, "ARCADE");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 1, makecol(000, 000, 000), -1, "VERSUS");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 2, makecol(000, 000, 000), -1, "EDITOR");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 3, makecol(000, 000, 000), -1, "OPÇÕES");
                textprintf_centre_ex(menu, font_30, 322, 227 + 30 * 4, makecol(000, 000, 000), -1, "SAIR");
            }
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 0, makecol(155, 155, 155), -1, "ARCADE");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 1, makecol(255, 255, 255), -1, "VERSUS");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 2, makecol(255, 255, 255), -1, "EDITOR");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 3, makecol(255, 255, 255), -1, "OPÇÕES");
            textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 4, makecol(255, 010, 005), -1, "SAIR");
            if (menu_op == 1)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 0, makecol(255, 170, 000), -1, "ARCADE");
            if (menu_op == 2)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 1, makecol(255, 170, 000), -1, "VERSUS");
            if (menu_op == 3)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 2, makecol(255, 170, 000), -1, "EDITOR");
            if (menu_op == 4)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 3, makecol(255, 170, 000), -1, "OPÇÕES");
            if (menu_op == 5)
                textprintf_centre_ex(menu, font_30, 320, 225 + 30 * 4, makecol(255, 170, 000), -1, "SAIR");
        }

        if (platform_host_menu_text_shadows()) {
            textprintf_right_ex(menu, font_debug, 629, 457, makecol(000, 000, 000), -1, "%s", HAMOOPI_BUILD_VERSION);
        }
        textprintf_right_ex(menu, font_debug, 627, 455, makecol(255, 255, 255), -1, "%s", HAMOOPI_BUILD_VERSION);
    }
    if (menu_cache) {
        draw_sprite(bufferx, menu_cache, 0, 0);
    }

}
