// Rayman Origins Wii U port - controller-specific texts.
//
// The GamePad, Pro Controller and Classic Controller all reach the game as a Classic
// Controller. For the message that names the controller style (text 4049, "The controls are
// in Classic style."), LocalisationManager::getText is pointed here (tools/game_patch.py) and
// asks for text 9049 (GamePad) or 9050 (Pro Controller) instead, which tools/loc_patch.py adds
// to the localisation file in sd:/rayman/mods. Without that file the original text is used.
#include <coreinit/memdefaultheap.h>
#include <coreinit/userconfig.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <whb/log.h>

typedef void (*GetTextFn)(void *ret, void *tmpl, const uint32_t *id, uint32_t lang);
// Distance from port_loc_gettext to Localisation_Template::getText (a local symbol of the game
// object), filled in after the link by tools/game_patch.py. A distance, because the loader
// moves the code: an absolute address patched in after the link would not be relocated.
volatile uint32_t port_loc_template_gettext __attribute__((used)) = 0xDEAD0001u;

#include "port.h"

extern volatile int port_pad_kind;
// The game's message "The controls are in Classic style" (text 4049, with the controller's picture) is about one
// player: which controller that player has, 0 Classic, 1 GamePad, 2 Pro. The picture (gx_render.c) goes with the text.
volatile int port_icon_kind = 1;
volatile uint32_t port_message_player = ~0u; // by port_message_text, in place of the game's buildText(4049)
__asm__(".section .text.port_message_text,\"ax\",@progbits\n.global port_message_text\n.type port_message_text,@function\n"
        "port_message_text: lwz 12, 4(29)\nlis 11, port_message_player@ha\nstw 12, port_message_player@l(11)\nb port_build_text_game\n.previous\n"
        ".section .text.port_build_text_game,\"ax\",@progbits\n.global port_build_text_game\n.type port_build_text_game,@function\n"
        "port_build_text_game: .long 0xDEAD0006\n.previous\n");
volatile int port_loc_has_pad_texts; // set by wii_dvd.c when the edited localisation file is used

// ---------------------------------------------------------------------------------------
// The language: from the Language page of the pause menus (controls.c), before that the console's own.
//
// The game reads all its languages at start-up and keeps the one of the system, wii_SCGetLanguage. When the player
// chooses another one, its texts are read from the same file again, into the Wii U's heap: the game's own memory is
// small. Texts already on the screen follow, because every text number the game gives to a text box gets the
// language in its upper bits, and a box gets its text again when its number is another one.
// ---------------------------------------------------------------------------------------
static const struct { const char *name; uint8_t itf, sc, uc; } sLanguages[LANGUAGES] = { // numbers in the game, on the Wii, on the Wii U
   {"English", 0, 1, 1}, {"French", 1, 3, 2}, {"German", 3, 2, 3}, {"Spanish", 4, 4, 5}, {"Italian", 5, 5, 4}, {"Dutch", 12, 6, 8}};
#define MAX_TEXT 10000
typedef struct { uint32_t at[MAX_TEXT]; uint16_t text[]; } Texts; // at: where text number n starts, 0 none
static Texts *sTexts[LANGUAGES];
static int sBoot = -1, sNow; // the language the game started in, the one shown
volatile uint32_t port_text_tag; // what text numbers get in their upper 8 bits: 0 for the language of the start

static int console_language(void)
{
   uint32_t v = 1;
   UCHandle h = UCOpen();
   if (h < 0) return 0;
   UCSysConfig c = {.name = "cafe.language", .dataType = UC_DATATYPE_UNSIGNED_INT, .dataSize = sizeof(v), .data = &v};
   UCError e = UCReadSysConfig(h, 1, &c);
   UCClose(h);
   for (int i = 0; e == UC_ERROR_OK && i < LANGUAGES; i++)
      if (sLanguages[i].uc == v) return i;
   return 0;
}

int port_language(void)
{
   if (sBoot < 0) {
      port_controls_load();
      int chosen = port_controls[CONTROL_LANGUAGE];
      sNow = chosen ? chosen - 1 : console_language();
      if (port_cfg("taalduits")) sNow = 2;
      if (port_cfg("taalfrans")) sNow = 1;
      sBoot = sNow;
      WHBLogPrintf("[loc] language: %s (%s)", sLanguages[sNow].name, chosen ? "chosen" : "the console's");
   }
   return sNow;
}

uint8_t wii_SCGetLanguage(void) { return sLanguages[port_language()].sc; }

static Texts *texts_read(int language)
{
   FILE *f = port_disc_open("/localisation/localisation.loc");
   if (!f) return NULL;
   fseek(f, 0, SEEK_END);
   long size = ftell(f);
   fseek(f, 0, SEEK_SET);
   uint32_t *d = size > 4 ? MEMAllocFromDefaultHeapEx((uint32_t)size, 64) : NULL;
   Texts *t = NULL;
   if (d && fread(d, 1, (size_t)size, f) == (size_t)size) {
      // number of languages; each: number, number of texts; each: number, length, UTF-16
      const uint8_t *p = (const uint8_t *)d + 4, *end = (const uint8_t *)d + size;
      uint32_t left = d[0], v[2];
      for (; left && end - p >= 8; left--) {
         memcpy(v, p, 8);
         p += 8;
         const uint8_t *start = p;
         uint32_t want = v[0] == sLanguages[language].itf, count = v[1], n = 1, i;
         for (i = 0; i < count && end - p >= 8; i++) {
            memcpy(v, p, 8);
            p += 8;
            if (v[1] > (uint32_t)(end - p) / 2) break;
            p += 2 * v[1];
            n += v[1] + 1;
         }
         if (i < count) break; // damaged
         if (!want) continue;
         t = MEMAllocFromDefaultHeapEx(sizeof(Texts) + 2 * n, 64);
         if (!t) break;
         memset(t->at, 0, sizeof(t->at));
         t->text[0] = 0;
         for (i = 0, n = 1, p = start; i < count; i++) {
            memcpy(v, p, 8);
            if (v[0] < MAX_TEXT && v[1]) {
               t->at[v[0]] = n;
               memcpy(t->text + n, p + 8, 2 * v[1]);
               t->text[n + v[1]] = 0;
               n += v[1] + 1;
            }
            p += 8 + 2 * v[1];
         }
         break;
      }
   }
   if (d) MEMFreeToDefaultHeap(d);
   fclose(f);
   return t;
}

// Returns whether the language is shown now. What was read stays, as another thread can be reading a text.
int port_language_set(int language)
{
   port_language();
   if (language != sBoot && !sTexts[language]) {
      Texts *t = texts_read(language);
      if (!t) {
         WHBLogPrintf("[loc] no texts for %s", sLanguages[language].name);
         return 0;
      }
      __sync_synchronize();
      sTexts[language] = t;
   }
   sNow = language;
   port_text_tag = language == sBoot ? 0 : (uint32_t)(language + 1) << 24;
   WHBLogPrintf("[loc] language: %s", sLanguages[language].name);
   return 1;
}

// For the GamePad's screen (gx_pad.h), which draws its texts itself: the language of the start is read as well.
void port_texts_load(void)
{
   int l = sBoot;
   if (l < 0 || sTexts[l]) return;
   Texts *t = texts_read(l);
   __sync_synchronize();
   sTexts[l] = t;
}

const uint16_t *port_text_of(uint32_t id)
{
   const Texts *t = sNow < LANGUAGES ? sTexts[sNow] : NULL;
   return t && id < MAX_TEXT && t->at[id] ? t->text + t->at[id] : NULL;
}

static uint32_t plain(uint32_t id) { return id >> 24 && id >> 24 <= LANGUAGES ? id & 0xFFFFFF : id; }

// UITextBox::setData and setTextAt load the number from the new text (r18, r4) and compare it with the one they have.
#define TAG(name, number, text) \
   __asm__(".section .text." name ",\"ax\",@progbits\n.global " name "\n.type " name ",@function\n" name ": lwz " number ", 0x18(" text ")\n" \
           "cmpwi " number ", -1\nbeqlr\nlis 12, port_text_tag@ha\nlwz 12, port_text_tag@l(12)\nclrlwi " number ", " number ", 8\n" \
           "or " number ", " number ", 12\nstw " number ", 0x18(" text ")\nblr\n.previous\n")
TAG("port_tag_data", "3", "18");
TAG("port_tag_text", "6", "4");

#define STUB(name, word) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" #name ": .long " word "\n.previous\n")
void port_string_game(void *string, const uint16_t *text); // String::String(const unsigned short *)
STUB(port_string_game, "0xDEAD0008");

// The voice that belongs to a text (UITextBox::launchAudio) goes by the number without the language.
void port_audio_path_game(void *ret, void *manager, const uint32_t *id);
STUB(port_audio_path_game, "0xDEAD0009");
float port_audio_volume_game(void *tmpl, const uint32_t *id);
STUB(port_audio_volume_game, "0xDEAD000A");
void port_audio_path(void *ret, void *manager, const uint32_t *id)
{
   uint32_t n = plain(*id);
   port_audio_path_game(ret, manager, &n);
}
float port_audio_volume(void *tmpl, const uint32_t *id)
{
   uint32_t n = plain(*id);
   return port_audio_volume_game(tmpl, &n);
}

// Same arguments as Localisation_Template::getText (called from game code, game r2/r13 live).
void port_loc_gettext(void *ret, void *tmpl, const uint32_t *id, uint32_t lang)
{
   uint32_t alt, number = plain(*id);
   const uint32_t *use = id = &number;
   static int logged;
   if ((*id == 4048 || *id == 4049) && logged < 12) {
      logged++;
      WHBLogPrintf("[loc] text %u asked, controller %d, pad texts %d", (unsigned)*id, (int)port_pad_kind, (int)port_loc_has_pad_texts);
   }
   if (*id == 4049) {
      int has = port_message_player < 4 ? port_player_has((int)port_message_player) : 0;
      port_icon_kind = has == 1 ? 1 : has == 5 ? 2 : has == 4 ? 0 : port_pad_kind;
      port_message_player = ~0u;
   }
   if (*id == 4049 && port_loc_has_pad_texts && port_icon_kind) {
      alt = port_icon_kind == 1 ? 9049 : 9050;
      use = &alt;
   } else if ((alt = port_controls_text(*id)) != *id) {
      use = &alt;
   }
   const Texts *t = sNow == sBoot ? NULL : sTexts[sNow];
   if (t && *use < MAX_TEXT && t->at[*use]) {
      port_string_game(ret, t->text + t->at[*use]);
      return;
   }
   ((GetTextFn)((uint32_t)port_loc_gettext + port_loc_template_gettext))(ret, tmpl, use, lang);
}
