/* raylib frontend. The game is drawn into a 128x128 buffer of palette indices,
 * which is then scaled up to the window. */
#include <raylib.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "audio.h"
#include "celeste.h"
#include "coop.h"
#include "network.h"
#include "tile.h"
#include "tilemap.h"

#define P8_W 128
#define P8_H 128
#define START_SCALE 4

static const Color base_palette[16] = {
	{0x00,0x00,0x00,255}, {0x1d,0x2b,0x53,255}, {0x7e,0x25,0x53,255}, {0x00,0x87,0x51,255},
	{0xab,0x52,0x36,255}, {0x5f,0x57,0x4f,255}, {0xc2,0xc3,0xc7,255}, {0xff,0xf1,0xe8,255},
	{0xff,0x00,0x4d,255}, {0xff,0xa3,0x00,255}, {0xff,0xec,0x27,255}, {0x00,0xe4,0x36,255},
	{0x29,0xad,0xff,255}, {0x83,0x76,0x9c,255}, {0xff,0x77,0xa8,255}, {0xff,0xcc,0xaa,255},
};

static unsigned char fb[P8_W*P8_H]; /* indices into base_palette */
static unsigned char pal[16];       /* pal() remapping, applied while drawing */

typedef struct { int w, h; unsigned char* px; } Sheet; /* one palette index per pixel */
static Sheet gfx, font;

/* ---- drawing ----------------------------------------------------------- */

static void reset_palette(void) {
	for (int i = 0; i < 16; i++) pal[i] = i;
}

static void pset(int x, int y, int col) {
	if (x >= 0 && x < P8_W && y >= 0 && y < P8_H) fb[x + y*P8_W] = pal[col & 15];
}

static void fill(int x, int y, int w, int h, int col) {
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) pset(x+i, y+j, col);
}

/* draw an 8x8 cell of a sheet. index 0 is transparent; col >= 0 recolors */
static void blit(const Sheet* s, int sx, int sy, int dx, int dy, int col, int flipx) {
	for (int y = 0; y < 8; y++) {
		for (int x = 0; x < 8; x++) {
			int u = sx + (flipx ? 7-x : x), v = sy + y;
			if (u < 0 || v < 0 || u >= s->w || v >= s->h) continue;
			int p = s->px[u + v*s->w];
			if (p) pset(dx+x, dy+y, col >= 0 ? col : p);
		}
	}
}

static void p8_line(int x0, int y0, int x1, int y1, int col) {
	#define CLAMP(v) v = v < 0 ? 0 : v > P8_W*4-1 ? P8_W*4-1 : v
	CLAMP(x0); CLAMP(y0); CLAMP(x1); CLAMP(y1);
	#undef CLAMP
	int dx = abs(x1-x0), dy = abs(y1-y0);
	int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
	int err = dx - dy;
	while (x0 != x1 || y0 != y1) { /* the end point is not drawn */
		pset(x0, y0, col);
		int e2 = 2*err;
		if (e2 > -dy) { err -= dy; x0 += sx; }
		if (e2 < dx)  { err += dx; y0 += sy; }
	}
}

static void p8_rectfill(int x0, int y0, int x1, int y1, int col) {
	fill(x0, y0, x1-x0+1, y1-y0+1, col);
}

static void p8_print(const char* str, int x, int y, int col) {
	for (; *str; str++, x += 4) {
		int c = *str & 0x7F;
		blit(&font, 8*(c%16), 8*(c/16), x, y, col % 16, 0);
	}
}

/* ---- loading ----------------------------------------------------------- */

static unsigned le32(const unsigned char* p) {
	return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
}

/* loads an uncompressed 1, 4 or 8 bit BMP, keeping the palette indices */
static Sheet load_bmp(const char* path) {
	Sheet s = {0};
	int size = 0;
	unsigned char* d = LoadFileData(path, &size);
	if (d && size > 54 && d[0] == 'B' && d[1] == 'M') {
		int offset = le32(d+10), w = le32(d+18), h = (int)le32(d+22), bpp = d[28];
		int top_down = h < 0;
		if (top_down) h = -h;
		int pitch = (w*bpp + 31)/32*4;
		if ((bpp == 1 || bpp == 4 || bpp == 8) && !le32(d+30) && w > 0 && offset + pitch*h <= size) {
			s.w = w;
			s.h = h;
			s.px = malloc(w*h);
			for (int y = 0; s.px && y < h; y++) {
				const unsigned char* row = d + offset + pitch*(top_down ? y : h-1-y);
				for (int x = 0; x < w; x++)
					s.px[x + y*w] = (row[x*bpp/8] >> (8 - bpp - x*bpp%8)) & ((1 << bpp) - 1);
			}
		}
	}
	UnloadFileData(d);
	if (!s.px) {
		fprintf(stderr, "error loading bmp '%s'\n", path);
		exit(1);
	}
	return s;
}

static void load_data(void) {
	gfx = load_bmp("data/gfx.bmp");
	font = load_bmp("data/font.bmp");

	static const int sndids[] = {0,1,2,3,4,5,6,7,8,9,13,14,15,16,23,35,37,38,40,50,51,54,55};
	for (size_t i = 0; i < sizeof sndids / sizeof *sndids; i++)
		Audio_LoadSound(sndids[i], TextFormat("data/snd%i.wav", sndids[i]));
	for (int id = 0; id <= 40; id += 10)
		Audio_LoadMusic(id, TextFormat("data/mus%i.ogg", id));
}

/* ---- on screen messages ------------------------------------------------ */

static char osd_text[200];
static int osd_timer;

static void osd_set(const char* text) {
	snprintf(osd_text, sizeof osd_text, "%s", text);
	puts(osd_text);
	osd_timer = 30;
}

static void osd_draw(void) {
	if (osd_timer <= 0) return;
	--osd_timer;
	int x = 4, y = 120 + (osd_timer < 10 ? 10-osd_timer : 0); /* slide off screen */
	int w = 4*(int)strlen(osd_text);
	p8_rectfill(x-2, y-2, x+w, y+6, 6);
	p8_rectfill(x-1, y-1, x+w-1, y+5, 0);
	p8_print(osd_text, x, y, 7);
}

/* ---- input ------------------------------------------------------------- */

/* bits 0-5 go to the game, the rest control the frontend */
enum { BTN_SAVE = 6, BTN_LOAD, BTN_EXIT, BTN_PAUSE, BTN_COUNT };
static const char* btn_names[BTN_COUNT] = {
	"left", "right", "up", "down", "jump", "dash", "save", "load", "exit", "pause"
};

/* same button names as SDL, so existing config files keep working */
static const struct { const char* name; int button; } pad_buttons[] = {
	{"a", GAMEPAD_BUTTON_RIGHT_FACE_DOWN}, {"b", GAMEPAD_BUTTON_RIGHT_FACE_RIGHT},
	{"x", GAMEPAD_BUTTON_RIGHT_FACE_LEFT}, {"y", GAMEPAD_BUTTON_RIGHT_FACE_UP},
	{"back", GAMEPAD_BUTTON_MIDDLE_LEFT}, {"guide", GAMEPAD_BUTTON_MIDDLE},
	{"start", GAMEPAD_BUTTON_MIDDLE_RIGHT},
	{"leftstick", GAMEPAD_BUTTON_LEFT_THUMB}, {"rightstick", GAMEPAD_BUTTON_RIGHT_THUMB},
	{"leftshoulder", GAMEPAD_BUTTON_LEFT_TRIGGER_1},
	{"rightshoulder", GAMEPAD_BUTTON_RIGHT_TRIGGER_1},
	{"dpup", GAMEPAD_BUTTON_LEFT_FACE_UP}, {"dpdown", GAMEPAD_BUTTON_LEFT_FACE_DOWN},
	{"dpleft", GAMEPAD_BUTTON_LEFT_FACE_LEFT}, {"dpright", GAMEPAD_BUTTON_LEFT_FACE_RIGHT},
};
#define NUM_PAD_BUTTONS ((int)(sizeof pad_buttons / sizeof *pad_buttons))

static struct { int btn, pad; } mappings[30]; /* pad indexes pad_buttons */
static int num_mappings;

static int find_pad_button(const char* name) {
	for (int i = 0; i < NUM_PAD_BUTTONS; i++)
		if (TextIsEqual(TextToLower(name), pad_buttons[i].name)) return i;
	return -1;
}

static void add_mapping(const char* btn, const char* pad) {
	int p = find_pad_button(pad);
	for (int b = 0; b < BTN_COUNT; b++) {
		if (p >= 0 && num_mappings < 30 && !strcmp(btn, btn_names[b])) {
			mappings[num_mappings].btn = b;
			mappings[num_mappings++].pad = p;
		}
	}
}

static void load_input_config(void) {
	const char* path = getenv("CCLESTE_INPUT_CFG_PATH");
	if (!path) path = "ccleste-input-cfg.txt";

	static const char* defaults[BTN_COUNT] = {
		"dpleft", "dpright", "dpup", "dpdown", "a", "b",
		"leftshoulder", "rightshoulder", "guide", "start"
	};

	FILE* f = fopen(path, "r");
	if (f) {
		char line[150], btn[31], pad[31];
		while (fgets(line, sizeof line, f))
			if (*line != '#' && sscanf(line, "%30s %30s", btn, pad) == 2) add_mapping(btn, pad);
		fclose(f);
		return;
	}
	for (int b = 0; b < BTN_COUNT; b++) add_mapping(btn_names[b], defaults[b]);
	f = fopen(path, "w");
	if (f) {
		fprintf(f, "# in-game \tcontroller\n");
		for (int b = 0; b < BTN_COUNT; b++) fprintf(f, "%s \t%s\n", btn_names[b], defaults[b]);
		fclose(f);
	}
}

static int read_gamepad(void) {
	int pad = 0, state = 0;
	while (pad < 4 && !IsGamepadAvailable(pad)) pad++;
	if (pad == 4) return 0;

	for (int i = 0; i < num_mappings; i++)
		if (IsGamepadButtonDown(pad, pad_buttons[mappings[i].pad].button)) state |= 1 << mappings[i].btn;

	float x = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X);
	float y = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y);
	if (x < -0.5f) state |= 1 << 0;
	if (x >  0.5f) state |= 1 << 1;
	if (y < -0.5f) state |= 1 << 2;
	if (y >  0.5f) state |= 1 << 3;
	return state;
}

static int read_keyboard(void) {
	int state = 0;
	if (IsKeyDown(KEY_LEFT))  state |= 1 << 0;
	if (IsKeyDown(KEY_RIGHT)) state |= 1 << 1;
	if (IsKeyDown(KEY_UP))    state |= 1 << 2;
	if (IsKeyDown(KEY_DOWN))  state |= 1 << 3;
	if (IsKeyDown(KEY_Z) || IsKeyDown(KEY_C) || IsKeyDown(KEY_N)) state |= 1 << 4;
	if (IsKeyDown(KEY_X) || IsKeyDown(KEY_V) || IsKeyDown(KEY_M)) state |= 1 << 5;
#ifdef CELESTE_TEST_HOOKS
	if (IsKeyDown(KEY_T)) state |= 0x40; /* tests only: go to the next room */
#endif
	return state;
}

/* ---- game callbacks ---------------------------------------------------- */

static int buttons_state;
static int current_music = -1;
static int camera_x, camera_y;
static int enable_screenshake = 1;

static uint64_t map_cell(int x, int y) {
	if (x < 0 || x >= TILEMAP_W || y < 0 || y >= TILEMAP_H) return 0;
	return tilemap_data[x + y*TILEMAP_W];
}

/* in a co-op game every room is simulated, but only the one the local player is in makes sounds */
static bool sound_is_mine(void) {
	if (!coop_active()) return true;
	if (coop_resimulating()) return false;
	return (Celeste_P8_context_players() >> coop_local_player()) & 1;
}

static int pico8emu(CELESTE_P8_CALLBACK_TYPE call, ...) {
	int ret = 0;
	va_list args;
	va_start(args, call);
	#define INT_ARG() va_arg(args, int)
	if (!enable_screenshake) camera_x = camera_y = 0;

	switch (call) {
		case CELESTE_P8_MUSIC: { /* music(idx,fade,mask) */
			int index = INT_ARG(), fade = INT_ARG();
			if (!sound_is_mine()) break;
			current_music = index;
			if (index == -1) Audio_StopMusic(fade);
			else Audio_PlayMusic(index, fade);
		} break;
		case CELESTE_P8_SPR: { /* spr(sprite,x,y,cols,rows,flipx,flipy) */
			int sprite = INT_ARG(), x = INT_ARG(), y = INT_ARG();
			(void)INT_ARG(); (void)INT_ARG(); /* always 1x1 */
			int flipx = INT_ARG();
			/* flipy is ignored, as it always has been in ccleste */
			if (sprite >= 0)
				blit(&gfx, 8*(sprite%16), 8*(sprite/16), x-camera_x, y-camera_y, -1, flipx);
		} break;
		case CELESTE_P8_BTN:
			break; //inputs are given with Celeste_P8_set_input()
		case CELESTE_P8_SFX: {
			int id = INT_ARG();
			if (sound_is_mine()) Audio_PlaySound(id);
		} break;
		case CELESTE_P8_PAL: {
			int a = INT_ARG(), b = INT_ARG();
			if (a >= 0 && a < 16 && b >= 0 && b < 16) pal[a] = b;
		} break;
		case CELESTE_P8_PAL_RESET:
			reset_palette();
			break;
		case CELESTE_P8_CIRCFILL: {
			int cx = INT_ARG() - camera_x, cy = INT_ARG() - camera_y;
			int r = INT_ARG(), col = INT_ARG();
			if (r <= 1) {
				fill(cx-1, cy, 3, 1, col);
				fill(cx, cy-1, 1, 3, col);
			} else if (r <= 2) {
				fill(cx-2, cy-1, 5, 3, col);
				fill(cx-1, cy-2, 3, 5, col);
			} else if (r <= 3) {
				fill(cx-3, cy-1, 7, 3, col);
				fill(cx-1, cy-3, 3, 7, col);
				fill(cx-2, cy-2, 5, 5, col);
			} else {
				for (int y = -r; y <= r; y++)
					for (int x = -r; x <= r; x++)
						if (x*x + y*y <= r*r + r) pset(cx+x, cy+y, col);
			}
		} break;
		case CELESTE_P8_PRINT: {
			const char* str = va_arg(args, const char*);
			int x = INT_ARG() - camera_x, y = INT_ARG() - camera_y;
			p8_print(str, x, y, INT_ARG());
		} break;
		case CELESTE_P8_RECTFILL:
		case CELESTE_P8_LINE: {
			int x0 = INT_ARG() - camera_x, y0 = INT_ARG() - camera_y;
			int x1 = INT_ARG() - camera_x, y1 = INT_ARG() - camera_y;
			int col = INT_ARG();
			if (call == CELESTE_P8_LINE) p8_line(x0, y0, x1, y1, col);
			else p8_rectfill(x0, y0, x1, y1, col);
		} break;
		case CELESTE_P8_ENTITY_AT: {
			int tx = INT_ARG(), ty = INT_ARG();
			ret = TILE_ENTITY(map_cell(tx, ty));
		} break;
		case CELESTE_P8_TILE_PARAMS: {
			int tx = INT_ARG(), ty = INT_ARG();
			ret = TILE_PARAMS(map_cell(tx, ty));
		} break;
		case CELESTE_P8_CAMERA:
			if (enable_screenshake) {
				camera_x = INT_ARG();
				camera_y = INT_ARG();
			}
			break;
		case CELESTE_P8_MAP: { /* map(mx,my,tx,ty,mw,mh,layer) */
			int mx = INT_ARG(), my = INT_ARG();
			int tx = INT_ARG(), ty = INT_ARG();
			int mw = INT_ARG(), mh = INT_ARG();
			int layer = INT_ARG();

			const Sheet* atlases[] = { &gfx }; /* atlas ids index into this */

			for (int x = 0; x < mw; x++) {
				for (int y = 0; y < mh; y++) {
					uint64_t cell = map_cell(x + mx, y + my);
					int atlas = TILE_ATLAS(cell);
					int mover = TILE_ENTITY(cell) == ENT_ZIP_MOVER;
					if (layer == LAYER_MOVER ? !mover : mover || TILE_LAYER(cell) != layer) continue;
					if (atlas >= (int)(sizeof atlases / sizeof *atlases)) continue;
					blit(atlases[atlas], 8*TILE_X(cell), 8*TILE_Y(cell),
					     tx+x*8 - camera_x, ty+y*8 - camera_y, -1, 0);
				}
			}
		} break;
	}
	#undef INT_ARG
	va_end(args);
	return ret;
}

/* ---- main -------------------------------------------------------------- */

/* what is going on with the other player */
static void draw_coop_hud(void) {
	if (!coop_active()) return;
	char text[32];
	const char* status = coop_status();
	if (!*status && !coop_synced()) status = "connecting";
	if (*status) {
		snprintf(text, sizeof text, "%s", status);
		int w = 4*(int)strlen(text), x = (P8_W-w)/2, y = 112;
		p8_rectfill(x-2, y-2, x+w, y+6, 0);
		p8_print(text, x, y, 7);
		return;
	}
	int me = coop_local_player(), other = 1 - me;
	int mine = Celeste_P8_player_level(me), theirs = Celeste_P8_player_level(other);
	if (theirs < 0 || theirs == mine) return;
	if (theirs >= 31) snprintf(text, sizeof text, "P%d TITLE", other+1);
	else if (theirs == 30) snprintf(text, sizeof text, "P%d SUMMIT", other+1);
	else snprintf(text, sizeof text, "P%d %dM", other+1, (theirs+1)*100);
	int w = 4*(int)strlen(text), x = P8_W-w-3, y = 120;
	p8_rectfill(x-2, y-2, x+w, y+6, 0);
	p8_print(text, x, y, other ? 10 : 8);
}

static void present(Texture2D screen) {
	static Color rgba[P8_W*P8_H];
	for (int i = 0; i < P8_W*P8_H; i++) rgba[i] = base_palette[fb[i]];
	UpdateTexture(screen, rgba);

	float w = GetScreenWidth(), h = GetScreenHeight();
	float size = w < h ? w : h;
	BeginDrawing();
	ClearBackground(BLACK);
	DrawTexturePro(screen, (Rectangle){0, 0, P8_W, P8_H},
	               (Rectangle){(w-size)/2, (h-size)/2, size, size},
	               (Vector2){0, 0}, 0, WHITE);
	EndDrawing(); /* also waits for the next frame and reads input */
}

int main(int argc, char** argv) {
	SetTraceLogLevel(LOG_WARNING);
#ifndef __EMSCRIPTEN__
	SetConfigFlags(FLAG_WINDOW_RESIZABLE); /* in a web page the canvas is sized by the page */
#endif
	InitWindow(P8_W*START_SCALE, P8_H*START_SCALE, "Celeste");
	if (!IsWindowReady()) return 1;
	SetExitKey(KEY_NULL); /* escape pauses instead */
	SetTargetFPS(30);
	HideCursor();

	Image blank = GenImageColor(P8_W, P8_H, BLACK);
	Texture2D screen = LoadTextureFromImage(blank);
	UnloadImage(blank);
	SetTextureFilter(screen, TEXTURE_FILTER_POINT);

	char* db = LoadFileText("gamecontrollerdb.txt");
	if (db) {
		SetGamepadMappings(db);
		UnloadFileText(db);
	}
	load_input_config();

	FILE* tas = NULL;
	if (argc > 1 && !(tas = fopen(argv[1], "r"))) perror(argv[1]);

	network_init();
	Audio_Init();
	reset_palette();
	load_data();

	Celeste_P8_set_call_func(pico8emu);
	void* initial_state = malloc(Celeste_P8_get_state_size());
	void* saved_state = NULL;
	int saved_music = -1;
	if (initial_state) Celeste_P8_save_state(initial_state);

	/* a fixed seed keeps TAS playback consistent */
	Celeste_P8_set_rndseed(tas ? 8 : (unsigned)time(NULL));
	Celeste_P8_init();

	FILE* fs = fopen("ccleste-start-fullscreen.txt", "r");
	const char* fs_env = getenv("CCLESTE_START_FULLSCREEN");
	if (fs || (fs_env && *fs_env)) ToggleBorderlessWindowed();
	if (fs) fclose(fs);

	int paused = 0, running = 1, reset_timer = 0, tas_frame = 0, prev_pad = 0;
	double last_time = GetTime();

	while (running && !WindowShouldClose()) {
		/* a co-op game starts when the other player connects, and ends when they leave */
		bool online = network_get_role() != 0 && network_is_connected();
		if (online && !coop_active()) {
			if (coop_start(network_get_role() - 1)) {
				Audio_StopAll();
				current_music = -1;
				paused = 0;
				char msg[48];
				snprintf(msg, sizeof msg, "co-op: you are player %d", network_get_role());
				osd_set(msg);
			}
		} else if (!online && coop_active()) {
			coop_stop();
			Audio_StopAll();
			current_music = -1;
			Celeste_P8_set_rndseed((unsigned)time(NULL));
			Celeste_P8_init();
			osd_set("partner left, single player");
		}
		bool coop = coop_active();

		/* hold F9 to reset */
		if (!coop && initial_state && IsKeyDown(KEY_F9)) {
			if (++reset_timer >= 30) {
				reset_timer = 0;
				osd_set("reset");
				paused = 0;
				Celeste_P8_load_state(initial_state);
				Celeste_P8_set_rndseed((unsigned)time(NULL));
				Audio_StopAll();
				current_music = -1;
				Celeste_P8_init();
			}
		} else reset_timer = 0;

		int pad = read_gamepad();
		int pressed = pad & ~prev_pad;
		prev_pad = pad;
		int shift = IsKeyDown(KEY_LEFT_SHIFT);

		if (IsKeyPressed(KEY_DELETE) || (pressed & (1 << BTN_EXIT))) running = 0;
#ifndef __EMSCRIPTEN__
		if (IsKeyPressed(KEY_F11)) {
			ToggleBorderlessWindowed();
			osd_set("toggle fullscreen");
		}
#endif
		if (IsKeyPressed(KEY_ESCAPE) || (pressed & (1 << BTN_PAUSE))) {
			if (coop) {
				osd_set("cannot pause online");
			} else {
				paused = !paused;
				Audio_SetPaused(paused);
			}
		}
		if (!coop && ((shift && IsKeyPressed(KEY_S)) || (pressed & (1 << BTN_SAVE)))) {
			if (!saved_state) saved_state = malloc(Celeste_P8_get_state_size());
			if (saved_state) {
				osd_set("save state");
				Celeste_P8_save_state(saved_state);
				saved_music = current_music;
			}
		}
		if (!coop && saved_state && ((shift && IsKeyPressed(KEY_D)) || (pressed & (1 << BTN_LOAD)))) {
			osd_set("load state");
			if (paused) paused = 0, Audio_SetPaused(0);
			Celeste_P8_load_state(saved_state);
			if (current_music != saved_music) {
				Audio_StopMusic(0);
				current_music = saved_music;
				if (saved_music >= 0) Audio_PlayMusic(saved_music, 0);
			}
		}
		if (IsKeyPressed(KEY_E)) {
			enable_screenshake = !enable_screenshake;
			osd_set(enable_screenshake ? "screenshake: on" : "screenshake: off");
		}

		if (!tas || coop) {
			buttons_state = read_keyboard() | (pad & 0x3F);
		} else if (!paused) {
			int btn = 0;
			if (++tas_frame == 1) btn = 1 << 4;
			else if (tas_frame > 80 && fscanf(tas, "%d,", &btn) != 1) btn = 0;
			buttons_state = btn;
		}

		if (paused) {
			int x0 = P8_W/2 - 3*4, y0 = 8;
			p8_rectfill(x0-1, y0-1, x0+6*4+1, y0+6+1, 6);
			p8_rectfill(x0, y0, x0+6*4, y0+6, 0);
			p8_print("paused", x0+1, y0+1, 7);
		} else if (coop) {
			coop_frame(buttons_state);   /* runs the game, with rollback */
			Celeste_P8_draw();
			draw_coop_hud();
		} else {
			Celeste_P8_set_input(0, buttons_state);
			Celeste_P8_update();
			Celeste_P8_draw();
		}
		osd_draw();

		double now = GetTime();
		Audio_Update((int)((now - last_time)*1000 + 0.5));
		last_time = now;

		/* when this machine is ahead of the other one it runs a bit slower so that they can catch up */
		SetTargetFPS(coop && coop_frames_ahead() > 0.5f ? 29 : 30);
		present(screen);
	}

	coop_stop();
	if (tas) fclose(tas);
	free(initial_state);
	free(saved_state);
	free(gfx.px);
	free(font.px);
	UnloadTexture(screen);
	Audio_Close();
	CloseWindow();
	return 0;
}
