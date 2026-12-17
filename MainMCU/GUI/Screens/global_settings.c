/*
 * 显示全局设置菜单并处理设备设置的调整。
 * Displays the global settings menu and handles changes to device settings.
 */

#include "global_settings.h"
#include "WM.h"
#include "dsp_realtime_control.h"
#include "../../../Components/Metronome/metronome_config.h"

static uint8_t is_para_slide = 0;
static GUI_RECT para_rect;

static WM_HWIN CreateGlobalWorkWindow(void);
static WM_HWIN hWinGlobalWork;
static WM_HWIN hWinMetronomePanel;
static WM_HWIN hWinMetronomeDots;
static uint8_t metronomePosition = METRONOME_POSITION_INVALID;
static uint8_t metronomeDotBeats;
static uint8_t metronomeDotSubdivisions;
static uint8_t metronomeDotAccent;
static uint8_t metronomePanelRequested;
static uint8_t metronomeToggleRequested;
static uint8_t metronomePanelDirty;
static uint8_t metronomeRunning;
static uint8_t metronomeLinkError;
static uint16_t metronomeConfigSent;
static uint32_t metronomeLastSend;

/* Session-only settings, independent of global/preset storage and drum tempo. */
static uint8_t metronomeBpm = 120;
static uint8_t metronomeSubdivision = 0;
static uint8_t metronomeMeter = 1;
static uint8_t metronomeAccent = 1;
static uint8_t metronomeSound = 0;

#define ID_WINDOW_0 (GUI_ID_USER + 0x00)
#define ID_BUTTON_0 (GUI_ID_USER + 0x01)
#define ID_BUTTON_1 (GUI_ID_USER + 0x02)
#define ID_BUTTON_2 (GUI_ID_USER + 0x03)
#define ID_BUTTON_3 (GUI_ID_USER + 0x04)
#define ID_BUTTON_4 (GUI_ID_USER + 0x05)
#define ID_BUTTON_5 (GUI_ID_USER + 0x06)
#define ID_BUTTON_6 (GUI_ID_USER + 0x07)

#define ID_BUTTON_11 (GUI_ID_USER + 0x0C)
#define ID_BUTTON_12 (GUI_ID_USER + 0x0D)
#define ID_BUTTON_13 (GUI_ID_USER + 0x0E)

#define ID_TEXT_0 (GUI_ID_USER + 0x10)
#define ID_TEXT_1 (GUI_ID_USER + 0x11)
#define ID_TEXT_2 (GUI_ID_USER + 0x12)
#define ID_TEXT_3 (GUI_ID_USER + 0x13)
#define ID_PROGBAR_0 (GUI_ID_USER + 0x14)
#define ID_PROGBAR_1 (GUI_ID_USER + 0x15)
#define ID_PROGBAR_2 (GUI_ID_USER + 0x16)
#define ID_TEXT_7 (GUI_ID_USER + 0x17)
#define ID_TEXT_8 (GUI_ID_USER + 0x18)
#define ID_BUTTON_METRONOME (GUI_ID_USER + 0x19)
#define ID_WINDOW_METRONOME (GUI_ID_USER + 0x1A)
#define ID_BUTTON_METRONOME_BACK (GUI_ID_USER + 0x1B)
#define ID_TEXT_METRONOME_TITLE (GUI_ID_USER + 0x1C)
#define ID_TEXT_METRONOME_BPM (GUI_ID_USER + 0x1D)
#define ID_BUTTON_METRONOME_MINUS5 (GUI_ID_USER + 0x1F)
#define ID_BUTTON_METRONOME_MINUS1 (GUI_ID_USER + 0x20)
#define ID_BUTTON_METRONOME_PLUS1 (GUI_ID_USER + 0x21)
#define ID_BUTTON_METRONOME_PLUS5 (GUI_ID_USER + 0x22)
#define ID_BUTTON_METRONOME_METER (GUI_ID_USER + 0x23)
#define ID_BUTTON_METRONOME_SUBDIVISION (GUI_ID_USER + 0x24)
#define ID_BUTTON_METRONOME_SOUND (GUI_ID_USER + 0x25)
#define ID_BUTTON_METRONOME_ACCENT (GUI_ID_USER + 0x26)
#define ID_BUTTON_METRONOME_TOGGLE (GUI_ID_USER + 0x27)

#define MY_MESSAGE_1 (WM_USER + 0)
#define MY_MESSAGE_2 (WM_USER + 1)
#define MY_MESSAGE_3 (WM_USER + 2)
#define MY_MESSAGE_4 (WM_USER + 3)
#define MY_MESSAGE_5 (WM_USER + 4)
#define MY_MESSAGE_6 (WM_USER + 5)
#define MY_MESSAGE_7 (WM_USER + 6)
#define MY_MESSAGE_8 (WM_USER + 7)
#define MY_MESSAGE_9 (WM_USER + 8)
#define MY_MESSAGE_10 (WM_USER + 9)
#define MY_MESSAGE_11 (WM_USER + 10)
#define MY_MESSAGE_12 (WM_USER + 11)

extern GUI_CONST_STORAGE GUI_BITMAP bmglobal_Icon_io;
extern GUI_CONST_STORAGE GUI_BITMAP bmglobal_Icon_usbaudio;
extern GUI_CONST_STORAGE GUI_BITMAP bmglobal_Icon_factoryreset;
extern GUI_CONST_STORAGE GUI_BITMAP bmglobal_Icon_exp2fs;
extern GUI_CONST_STORAGE GUI_BITMAP bmglobal_Icon_display;
extern GUI_CONST_STORAGE GUI_BITMAP bmglobal_Icon_about;
extern GUI_CONST_STORAGE GUI_BITMAP bmcopyright_sign;

GUI_CONST_STORAGE GUI_BITMAP *GlobalBitmap[] =
{
	&bmglobal_Icon_io,&bmglobal_Icon_usbaudio,&bmglobal_Icon_exp2fs,
	&bmglobal_Icon_display,&bmglobal_Icon_about,&bmglobal_Icon_factoryreset
};

const uint8_t GlobalText[6] = 
{
	STATIC_STR_GLOBAL_IO, STATIC_STR_GLOBAL_USB, STATIC_STR_GLOBAL_EXP2FS,
	STATIC_STR_GLOBAL_DISPLAY, STATIC_STR_GLOBAL_ABOUT, STATIC_STR_GLOBAL_FRESET
};

#define IO_INDEX 0
#define USB_INDEX 1
#define EXP2FS_INDEX 2
#define DISPLAY_INDEX 3
#define ABOUT_INDEX 4
#define FACTORY_RST_INDEX 5

#define KONB1_INDEX		0
#define KONB2_INDEX		1
#define KONB3_INDEX		2

const char *ch[] = {"Omni", "1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16" };
const char *dB[] = {"-20dB","-19dB","-18dB","-17dB","-16dB","-15dB","-14dB","-13dB",
					"-12dB","-11dB","-10dB","-9dB", "-8dB", "-7dB", "-6dB", "-5dB",
					"-4dB", "-3dB", "-2dB", "-1dB", "0dB",  "+1dB", "+2dB", "+3dB",
					"+4dB", "+5dB", "+6dB", "+7dB", "+8dB", "+9dB", "+10dB", "+11dB",
					"+12dB", "+13dB", "+14dB", "+15dB", "+16dB", "+17dB", "+18dB", "+19dB", 
					"+20dB"};
const char *TimeStr[] = {"", "1", "5", "10","20","30","40","50","60",};

static const GUI_WIDGET_CREATE_INFO _aDialogCreate[] =
{
	{WINDOW_CreateIndirect, "Window", ID_WINDOW_0, 0, 0, 800, 480, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_0, 20, 0, 146, 80, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME, 590, 0, 190, 80, 0, 0x0, 0},

	{BUTTON_CreateIndirect, "Button", ID_BUTTON_1, 60, 92, 180, 124, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_2, 310, 92, 180, 124, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_3, 560, 92, 180, 124, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_4, 60, 228, 180, 124, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_5, 310, 228, 180, 124, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_6, 560, 228, 180, 124, 0, 0x0, 0},

	{BUTTON_CreateIndirect, "<", ID_BUTTON_11, 11, 369, 86, 106, 0, 0x0, 0},
	{BUTTON_CreateIndirect, ">", ID_BUTTON_12, 703, 369, 86, 106, 0, 0x0, 0},
	{BUTTON_CreateIndirect, "Button", ID_BUTTON_13, 108, 437, 22, 20, 0, 0x0, 0},

	{TEXT_CreateIndirect, "GLOBAL", ID_TEXT_0, 323, 30, 154, 22, 0, 0x64, 0},
	{TEXT_CreateIndirect, "Text", ID_TEXT_1, 98, 370, 200, 50, 0, 0x64, 0},
	{TEXT_CreateIndirect, "Text", ID_TEXT_2, 300, 370, 200, 50, 0, 0x64, 0},
	{TEXT_CreateIndirect, "Text", ID_TEXT_3, 512, 370, 180, 50, 0, 0x64, 0},
	{PROGBAR_CreateIndirect, "", ID_PROGBAR_0, 109, 420, 180, 50, 0, 0x0, 0},
	{PROGBAR_CreateIndirect, "", ID_PROGBAR_1, 310, 420, 180, 50, 0, 0x0, 0},
	{PROGBAR_CreateIndirect, "", ID_PROGBAR_2, 512, 420, 180, 50, 0, 0x0, 0},
	{TEXT_CreateIndirect, " ", ID_TEXT_7, 108, 369, 502, 51, 0, 0x0, 0},
	{TEXT_CreateIndirect, " ", ID_TEXT_8, 130, 420, 570, 55, 0, 0x0, 0},
};

/* The panel follows the device background/text colors. Signal colors have
 * fixed meanings and contrasting foregrounds across the device themes (BGR).
 */
#define METRO_MUTED       0x00c7bdb2u
#define METRO_INK         0x00232710u
#define METRO_TEAL        0x00cbe561u
#define METRO_TEAL_DARK   0x00333818u
#define METRO_AMBER       0x005fb8f1u
#define METRO_AMBER_DARK  0x001c3649u
#define METRO_IDLE_DOT    0x00332b20u
#define METRO_DOT_FRAME   0x006e6353u

#define METRO_DOTS_X 24
#define METRO_DOTS_Y 158
#define METRO_DOTS_W 752
#define METRO_DOTS_H 109

static const GUI_RECT metronomeStatusRect = {604, 21, 775, 50};

typedef struct
{
	const char *title;
	const char *status[3]; /* Stopped, running, link error. */
	const char *labels[4]; /* Meter, subdivision, sound, accent. */
	const char *notes[METRONOME_SUBDIVISION_COUNT];
	const char *sounds[METRONOME_SOUND_COUNT];
	const char *accent[2];
	const char *transport[2];
	const char *position;
	const char *noPosition;
} MetronomeStrings;

static const MetronomeStrings *MetronomeText(void)
{
	static const MetronomeStrings english = {
		"Metronome", {"Stopped", "Running", "DSP link error"},
		{"METER", "SUBDIVISION", "SOUND", "FIRST BEAT ACCENT"},
		{"Quarter", "Eighth", "Triplet", "Sixteenth"}, {"Click", "Wood", "Beep"},
		{"Off", "On · Bell"}, {"Start", "Stop"},
		"Beat %u of %u · subdivision %u of %u", "No active beat"
	};
	static const MetronomeStrings spanish = {
		"Metrónomo", {"Detenido", "En marcha", "Error de enlace DSP"},
		{"COMPÁS", "SUBDIVISIÓN", "SONIDO", "ACENTO DEL PRIMER PULSO"},
		{"Negras", "Corcheas", "Tresillos", "Semicorcheas"}, {"Clic", "Madera", "Pitido"},
		{"No", "Sí · Campana"}, {"Iniciar", "Detener"},
		"Pulso %u de %u · subdivisión %u de %u", "Sin pulso activo"
	};
	uint16_t language;
	Getlanguagetype(&language);
	return language == 3u ? &spanish : &english; /* Same index as StrArr; English fallback. */
}

static const GUI_WIDGET_CREATE_INFO metronomePanelWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRONOME, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_BACK, 20, 7, 146, 54, 0, 0, 0},
	{TEXT_CreateIndirect, "", ID_TEXT_METRONOME_TITLE, 260, 12, 280, 46, 0, 0, 0},
	{BUTTON_CreateIndirect, "-5", ID_BUTTON_METRONOME_MINUS5, 24, 83, 97, 60, 0, 0, 0},
	{BUTTON_CreateIndirect, "-1", ID_BUTTON_METRONOME_MINUS1, 131, 83, 97, 60, 0, 0, 0},
	{TEXT_CreateIndirect, "", ID_TEXT_METRONOME_BPM, 272, 82, 155, 62, 0, 0, 0},
	{BUTTON_CreateIndirect, "+1", ID_BUTTON_METRONOME_PLUS1, 572, 83, 97, 60, 0, 0, 0},
	{BUTTON_CreateIndirect, "+5", ID_BUTTON_METRONOME_PLUS5, 679, 83, 97, 60, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_METER, 24, 279, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_SUBDIVISION, 407, 279, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_SOUND, 24, 347, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_ACCENT, 407, 347, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_TOGGLE, 24, 417, 752, 52, 0, 0, 0},
};

static int DrawMetronomeButton(const WIDGET_ITEM_DRAW_INFO *item)
{
	int id = WM_GetId(item->hWin);
	int back = id == ID_BUTTON_METRONOME_BACK;
	int transport = id == ID_BUTTON_METRONOME_TOGGLE;
	int pressed = BUTTON_IsPressed(item->hWin);
	int x0 = item->x0, y0 = item->y0, x1 = item->x1, y1 = item->y1;
	int middle = (y0 + y1) / 2;

	if (item->Cmd == WIDGET_ITEM_DRAW_BACKGROUND)
	{
		GUI_SetColor(SetUserColor(COLOR_BK));
		GUI_FillRect(x0, y0, x1, y1);
		if (!back || pressed)
		{
			/* Darken the pressed theme color so light text remains legible. */
			GUI_SetColor(transport ? (pressed ? 0x00a9c747u : METRO_TEAL) :
				(pressed ? (SetUserColor(COLOR_BTN1_PRESSED) & 0x00fefefeu) >> 1 :
					SetUserColor(COLOR_BTN2_UNPRESSED)));
			GUI_FillRoundedRect(x0, y0, x1, y1, 10);
			if (!transport)
			{
				uint8_t pen = GUI_SetPenSize(1);
				GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
				GUI_DrawRoundedRect(x0, y0, x1, y1, 10);
				GUI_SetPenSize(pen);
			}
		}
		return 0;
	}
	if (item->Cmd != WIDGET_ITEM_DRAW_TEXT)
		return BUTTON_DrawSkinFlex(item);

	GUI_SetTextMode(GUI_TM_TRANS);
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	if (id >= ID_BUTTON_METRONOME_METER && id <= ID_BUTTON_METRONOME_ACCENT)
	{
		static const char *const meters[] = {"3/4", "4/4", "6/4"};
		const MetronomeStrings *strings = MetronomeText();
		const char *values[] = {meters[metronomeMeter], strings->notes[metronomeSubdivision],
			strings->sounds[metronomeSound], strings->accent[metronomeAccent]};
		int option = id - ID_BUTTON_METRONOME_METER;

		GUI_SetFont(GUI_FONT_16_1);
		GUI_SetColor(METRO_MUTED);
		GUI_DispStringAt(strings->labels[option], x0 + 17, y0 + 8);
		uint8_t pen = GUI_SetPenSize(2);
		GUI_DrawLine(x1 - 29, middle - 6, x1 - 22, middle);
		GUI_DrawLine(x1 - 22, middle, x1 - 29, middle + 6);
		GUI_SetPenSize(pen);
		GUI_SetFont(GUI_FONT_24B_1);
		GUI_SetColor(id == ID_BUTTON_METRONOME_ACCENT && metronomeAccent ?
			METRO_AMBER : SetUserColor(COLOR_TEXT_LIGHT));
		GUI_DispStringAt(values[option], x0 + 17, y0 + 27);
	}
	else
	{
		GUI_RECT rect = {x0, y0, x1, y1};
		if (transport)
		{
			const char *label = MetronomeText()->transport[metronomeRunning];
			GUI_SetFont(GUI_FONT_24B_1);
			rect.x0 = (x0 + x1 - GUI_GetStringDistX(label) - 25) / 2;
			GUI_SetColor(METRO_INK);
			if (metronomeRunning)
				GUI_FillRoundedRect(rect.x0, middle - 7, rect.x0 + 14, middle + 7, 2);
			else
			{
				const GUI_POINT play[] = {{0, -8}, {0, 8}, {14, 0}};
				GUI_FillPolygon(play, GUI_COUNTOF(play), rect.x0, middle);
			}
			rect.x0 += 25;
			GUI_DispStringInRect(label, &rect, GUI_TA_LEFT | GUI_TA_VCENTER);
		}
		else
		{
			char label[32];
			BUTTON_GetText(item->hWin, label, sizeof(label));
			GUI_SetFont(back ? &GUI_Fontmp100ENCNRegular34 : &GUI_Fontmp100ENCNRegular30);
			GUI_DispStringInRect(label, &rect, GUI_TA_HCENTER | GUI_TA_VCENTER);
		}
	}
	return 0;
}

static void MetronomeDotsCallback(WM_MESSAGE *message)
{
	if (message->MsgId != WM_PAINT)
	{
		WM_DefaultProc(message);
		return;
	}

	const int center = METRO_DOTS_W / 2;
	const int valid = metronomePosition != METRONOME_POSITION_INVALID;
	const int beat = valid ? metronomePosition / metronomeDotSubdivisions : -1;
	const int sub = valid ? metronomePosition % metronomeDotSubdivisions : -1;
	GUI_RECT caption = {0, 80, METRO_DOTS_W - 1, METRO_DOTS_H - 3};
	char position[64];
	uint8_t pen = GUI_SetPenSize(1);

	GUI_SetBkColor(SetUserColor(COLOR_BK));
	GUI_Clear();
	GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
	GUI_FillRoundedRect(0, 0, METRO_DOTS_W - 1, METRO_DOTS_H - 1, 14);
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawRoundedRect(0, 0, METRO_DOTS_W - 1, METRO_DOTS_H - 1, 14);
	GUI_SetTextMode(GUI_TM_TRANS);
	GUI_SetFont(GUI_FONT_16B_ASCII);
	for (int i = 0; i < metronomeDotBeats; ++i)
	{
		int x = center + (2 * i + 1 - metronomeDotBeats) * 34;
		int accent = i == 0 && metronomeDotAccent;
		GUI_COLOR hue = accent ? METRO_AMBER : METRO_TEAL;
		GUI_RECT number = {x - 14, 14, x + 14, 42};
		char label[] = {(char)('1' + i), 0};

		GUI_SetColor(beat == i ? hue : (accent ? METRO_AMBER_DARK : METRO_IDLE_DOT));
		GUI_FillCircle(x, 28, 14);
		GUI_SetColor(accent || beat == i ? hue : METRO_DOT_FRAME);
		GUI_DrawCircle(x, 28, 14);
		if (beat == i)
			GUI_DrawCircle(x, 28, 20);
		GUI_SetColor(beat == i ? METRO_INK : (accent ? METRO_AMBER : METRO_MUTED));
		GUI_DispStringInRect(label, &number, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}

	for (int i = 0; i < metronomeDotSubdivisions; ++i)
	{
		int x = center + (2 * i + 1 - metronomeDotSubdivisions) * 10;
		GUI_SetColor(sub == i ? (metronomePosition == 0 && metronomeDotAccent ? METRO_AMBER : METRO_TEAL) : METRO_MUTED);
		if (sub == i)
			GUI_FillCircle(x, 67, 5);
		else
			GUI_DrawCircle(x, 67, 4);
	}

	const MetronomeStrings *strings = MetronomeText();
	if (valid)
		snprintf(position, sizeof(position), strings->position, (unsigned int)(beat + 1),
			(unsigned int)metronomeDotBeats, (unsigned int)(sub + 1),
			(unsigned int)metronomeDotSubdivisions);
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect(valid ? position : strings->noPosition, &caption, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_SetPenSize(pen);
}

static void UpdateMetronomeDots(uint8_t position)
{
	uint8_t beats = metronome_beats(metronomeMeter);
	uint8_t subdivisions = metronomeSubdivision + 1u;
	if (position == metronomePosition && beats == metronomeDotBeats &&
		subdivisions == metronomeDotSubdivisions && metronomeAccent == metronomeDotAccent)
		return;
	metronomePosition = position;
	metronomeDotBeats = beats;
	metronomeDotSubdivisions = subdivisions;
	metronomeDotAccent = metronomeAccent;
	if (hWinMetronomeDots)
		WM_InvalidateWindow(hWinMetronomeDots);
}

static void DrawMetronomeHeader(void)
{
	GUI_RECT statusText = metronomeStatusRect;
	GUI_RECT bpmLabel = {436, 100, 510, 142};
	GUI_COLOR statusColor = metronomeLinkError ? METRO_AMBER : (metronomeRunning ? METRO_TEAL : METRO_MUTED);
	const char *status = MetronomeText()->status[metronomeLinkError ? 2 : metronomeRunning];
	int width;

	GUI_SetBkColor(SetUserColor(COLOR_BK));
	GUI_Clear();
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawHLine(68, 0, 799);
	GUI_SetFont(GUI_FONT_16_1);
	width = GUI_GetStringDistX(status) + 35;
	if (width < 111)
		width = 111;
	if (statusText.x1 - width > statusText.x0)
		statusText.x0 = statusText.x1 - width;
	GUI_SetColor(metronomeLinkError ? METRO_AMBER_DARK : (metronomeRunning ? METRO_TEAL_DARK : METRO_IDLE_DOT));
	GUI_FillRoundedRect(statusText.x0, statusText.y0, statusText.x1, statusText.y1, 14);
	GUI_SetColor(statusColor);
	GUI_FillCircle(statusText.x0 + 13, 35, 4);
	statusText.x0 += 25;
	GUI_SetTextMode(GUI_TM_TRANS);
	GUI_DispStringInRect(status, &statusText, GUI_TA_LEFT | GUI_TA_VCENTER);
	GUI_SetFont(GUI_FONT_20_ASCII);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect("BPM", &bpmLabel, GUI_TA_LEFT | GUI_TA_VCENTER);
}

static void LocalizeMetronomePanel(WM_HWIN window)
{
	BUTTON_SetText(WM_GetDialogItem(window, ID_BUTTON_METRONOME_BACK), LoadString(STATIC_STR_BACK));
	TEXT_SetText(WM_GetDialogItem(window, ID_TEXT_METRONOME_TITLE), MetronomeText()->title);
	metronomePanelDirty = 1;
}

static void RefreshMetronomePanel(WM_HWIN window)
{
	char bpm[4];

	snprintf(bpm, sizeof(bpm), "%u", (unsigned int)metronomeBpm);
	TEXT_SetText(WM_GetDialogItem(window, ID_TEXT_METRONOME_BPM), bpm);
	for (int id = ID_BUTTON_METRONOME_METER; id <= ID_BUTTON_METRONOME_TOGGLE; ++id)
		WM_InvalidateWindow(WM_GetDialogItem(window, id));
	WM_InvalidateRect(window, &metronomeStatusRect);
	metronomePanelDirty = 0;
}

static void AdjustMetronomeBpm(int step)
{
	int bpm = metronomeBpm + step;
	if (bpm < METRONOME_BPM_MIN)
		bpm = METRONOME_BPM_MIN;
	if (bpm > METRONOME_BPM_MAX)
		bpm = METRONOME_BPM_MAX;
	metronomeBpm = (uint8_t)bpm;
}

static void MetronomePanelCallback(WM_MESSAGE *message)
{
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
	{
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_BACK), DrawMetronomeButton);
		for (int id = ID_TEXT_METRONOME_TITLE; id <= ID_TEXT_METRONOME_BPM; ++id)
		{
			WM_HWIN text = WM_GetDialogItem(message->hWin, id);
			TEXT_SetFont(text, id == ID_TEXT_METRONOME_BPM ?
				&GUI_Fontmp100ENCNRegular60 : &GUI_Fontmp100ENCNRegular34);
			TEXT_SetTextColor(text, SetUserColor(COLOR_TEXT_LIGHT));
			TEXT_SetTextAlign(text, GUI_TA_VCENTER | (id == ID_TEXT_METRONOME_BPM ? GUI_TA_RIGHT : GUI_TA_HCENTER));
		}
		for (int id = ID_BUTTON_METRONOME_MINUS5; id <= ID_BUTTON_METRONOME_TOGGLE; ++id)
			BUTTON_SetSkin(WM_GetDialogItem(message->hWin, id), DrawMetronomeButton);

		UpdateMetronomeDots(METRONOME_POSITION_INVALID);
		hWinMetronomeDots = WM_CreateWindowAsChild(METRO_DOTS_X, METRO_DOTS_Y, METRO_DOTS_W, METRO_DOTS_H,
			message->hWin, WM_CF_SHOW | WM_CF_DISABLED, MetronomeDotsCallback, 0);
		LocalizeMetronomePanel(message->hWin);
		RefreshMetronomePanel(message->hWin);
		break;
	}
	case WM_PAINT:
		DrawMetronomeHeader();
		break;
	case WM_NOTIFY_PARENT:
		if (message->Data.v != WM_NOTIFICATION_RELEASED)
			break;

		switch (WM_GetId(message->hWinSrc))
		{
		case ID_BUTTON_METRONOME_BACK:
			metronomePanelRequested = 0;
			return;
		case ID_BUTTON_METRONOME_TOGGLE:
			metronomeToggleRequested = 1;
			return;
		case ID_BUTTON_METRONOME_MINUS5:
			AdjustMetronomeBpm(-5);
			break;
		case ID_BUTTON_METRONOME_MINUS1:
			AdjustMetronomeBpm(-1);
			break;
		case ID_BUTTON_METRONOME_PLUS1:
			AdjustMetronomeBpm(1);
			break;
		case ID_BUTTON_METRONOME_PLUS5:
			AdjustMetronomeBpm(5);
			break;
		case ID_BUTTON_METRONOME_SUBDIVISION:
			metronomeSubdivision = (metronomeSubdivision + 1u) % METRONOME_SUBDIVISION_COUNT;
			break;
		case ID_BUTTON_METRONOME_METER:
			metronomeMeter = (metronomeMeter + 1u) % METRONOME_METER_COUNT;
			break;
		case ID_BUTTON_METRONOME_SOUND:
			metronomeSound = (metronomeSound + 1u) % METRONOME_SOUND_COUNT;
			break;
		case ID_BUTTON_METRONOME_ACCENT:
			metronomeAccent ^= 1u;
			break;
		default:
			return;
		}
		metronomePanelDirty = 1;
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

static uint16_t MetronomeConfig(uint8_t enabled)
{
	return metronome_pack_config(metronomeBpm, metronomeSubdivision, metronomeMeter,
		metronomeAccent, metronomeSound, enabled);
}

/* Control SPI is synchronous. Call only in the state loop or in deinit, never
 * in a widget notification. If both attempts fail, the DSP lease expires.
 */
static uint8_t SendMetronomeStop(void)
{
	uint16_t config = MetronomeConfig(0);
	metronomeRunning = 0;
	return ADSP_SetMetronome(config, 0, NULL) || ADSP_SetMetronome(config, 0, NULL);
}

static void ServiceMetronomePanel(void)
{
	uint32_t now = GetSysTime();
	uint16_t config = MetronomeConfig(1);
	uint8_t position = metronomePosition;
	uint8_t toggle = metronomeToggleRequested;
	metronomeToggleRequested = 0;

	if (toggle && metronomeRunning)
	{
		metronomeLinkError = !SendMetronomeStop();
		metronomePanelDirty = 1;
	}
	else if (toggle || (metronomeRunning && (config != metronomeConfigSent ||
		now - metronomeLastSend >= METRONOME_REFRESH_MS)))
	{
		/* Count from the request start, not the ACK, so waiting on SPI
		 * doesn't extend the poll interval. No polls while stopped.
		 */
		metronomeLastSend = now;
		if (ADSP_SetMetronome(config, toggle, &position))
		{
			metronomePanelDirty |= !metronomeRunning;
			metronomeRunning = 1;
			metronomeLinkError = 0;
			metronomeConfigSent = config;
		}
		else
		{
			/* A missed ACK doesn't tell us whether the DSP heard Start. */
			SendMetronomeStop();
			metronomeLinkError = 1;
			metronomePanelDirty = 1;
		}
	}

	UpdateMetronomeDots(metronomeRunning ? position : METRONOME_POSITION_INVALID);
	if (metronomePanelDirty)
		RefreshMetronomePanel(hWinMetronomePanel);
}

static void CloseMetronomePanel(void)
{
	metronomeToggleRequested = 0;
	if (metronomeRunning)
		metronomeLinkError = !SendMetronomeStop();

	if (hWinMetronomePanel)
	{
		GUI_EndDialog(hWinMetronomePanel, 0);
		hWinMetronomePanel = 0;
		hWinMetronomeDots = 0;
	}
}

static const uint16_t GlobalRectXY[11][4] =
{
	{58, 91, 184 + 58, 216},
	{308, 91, 184 + 308, 216},
	{558, 91, 184 + 558, 216},
	{58, 227, 184 + 58, 352},
	{308, 227, 184 + 308, 352},
	{558, 227, 184 + 558, 352},
	{11, 369, 11 + 86, 369 + 106},
	{103, 368, 103 + 192, 476},
	{304, 368, 304 + 192, 476},
	{505, 368, 505 + 192, 476},
	{703, 369, 703 + 86, 369 + 106},
};

uint8_t GlobalMainSelIndex_pre = 0;
uint8_t GlobalMainSelIndex = 0;
uint8_t GlobalSecondPage = 0;
uint8_t GlobalSecondPage_pre = 0;
uint32_t GLOBAL_BackState = GLOBAL_WORK_STATE;
static uint16_t language_pre;
uint8_t GlobalRedrawFlag = 0;
GUI_PID_STATE GlobalState;
TouchClickMessage Global_touchClickMsg;

static int _DrawSkinFlex_BTN(const WIDGET_ITEM_DRAW_INFO * pDrawItemInfo)
{
	char acBuffer[30];
	GUI_RECT Rect;
	switch (pDrawItemInfo->Cmd)
	{
	case WIDGET_ITEM_DRAW_TEXT:
		BUTTON_GetText(pDrawItemInfo->hWin, acBuffer, sizeof(acBuffer));
		GUI_SetTextMode(GUI_TM_TRANS);
		Rect.x0 = pDrawItemInfo->x0;
		Rect.y0 = pDrawItemInfo->y0 + 80;
		Rect.x1 = pDrawItemInfo->x1;
		Rect.y1 = pDrawItemInfo->y1;
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT_SPECIAL));
		GUI_SetFont(&GUI_Fontmp100ENCNRegular30);
		GUI_DispStringInRect(acBuffer, &Rect, GUI_TA_HCENTER | GUI_TA_VCENTER);
		break;
	case WIDGET_ITEM_DRAW_BACKGROUND:
		GUI_SetPenSize(3);
		GUI_SetColor(SetUserColor(COLOR_BK));
		GUI_FillRoundedRect(pDrawItemInfo->x0, pDrawItemInfo->y0, pDrawItemInfo->x1, pDrawItemInfo->y1, 3);
		break;
	default:
		return BUTTON_DrawSkinFlex(pDrawItemInfo);
	}
	return 0;
}

void GlobalFocusFunc(uint8_t  MainSelIndex)
{
	uint8_t i = 0;

	GUI_SetPenSize(1);

	GUI_SetColor(SetUserColor(COLOR_SEL_LINE));	
	GUI_DrawRoundedRect(GlobalRectXY[MainSelIndex][0], GlobalRectXY[MainSelIndex][1], GlobalRectXY[MainSelIndex][2], GlobalRectXY[MainSelIndex][3],3);

	if (MainSelIndex < ABOUT_INDEX)
	{
		for (i = 7; i < 10; i++)
		{
			GUI_SetColor(SetUserColor(COLOR_MAIN_LINE));
			GUI_DrawRoundedRect(GlobalRectXY[i][0], GlobalRectXY[i][1], GlobalRectXY[i][2], GlobalRectXY[i][3], 3);
		}
	}
	else if(MainSelIndex == ABOUT_INDEX)
	{
		GUI_SetColor(SetUserColor(COLOR_MAIN_LINE));
		GUI_DrawRoundedRect(103, 368, 505 + 192, 476, 3);
	}
}

uint32_t Globalfirst_pressed_time;
uint32_t Globalfirst_unpressed_time;

static uint8_t  GlobalTouchUserFunc(const GUI_PID_STATE * pState)
{
	uint8_t i;
	uint32_t Time = GetSysTime();
	static WM_MESSAGE *TouchUserMsg;
	static uint8_t konb_id = 0xff;
	static uint8_t konb_id_pre = 0xff;
	static uint8_t konb_state = 0;
	static int x_temp;
	uint8_t send_msg = 0xff;

	if (konb_state != 4)
	{
		for (i = 0; i < 3; i++)
		{
			if ((pState->x >= GlobalRectXY[i + 7][0]) &&
				(pState->x <= GlobalRectXY[i + 7][2]) &&
				(pState->y >= GlobalRectXY[i + 7][1]) &&
				(pState->y <= GlobalRectXY[i + 7][3]))
			{
				konb_id = i;
				break;
			}
			else
			{
				konb_id = 0xff;
			}
		}
	}
	if (konb_id != 0xff)
	{
		if (konb_id_pre == konb_id)
		{
			if (konb_state == 0)
			{
				if (pState->Pressed == 1)
				{
					konb_state = 1;
					x_temp = pState->x;
					Globalfirst_pressed_time = GetSysTime();
				}
			}
			else if (konb_state == 1)
			{
				if (pState->Pressed == 1)
				{
					if ((x_temp + Filter_data) < pState->x)
					{
						x_temp = pState->x;
						konb_state = 4;
						send_msg = MSG_ADD;
					}
					else if ((x_temp - Filter_data) > (pState->x))
					{
						x_temp = pState->x;
						konb_state = 4;
						send_msg = MSG_SUB;
					}
					else if ((Time - Globalfirst_pressed_time) == LONGTAPTIME)
					{
						send_msg = MSG_LONGTAP;
						konb_state = 1;
					}
					else
					{
						konb_state = 1;
					}
				}
				else if (pState->Pressed == 0)
				{
					if ((Time - Globalfirst_pressed_time) < SHORTTAPTIME)
					{
						Globalfirst_unpressed_time = Time;
						konb_state = 0;
						send_msg = MSG_TAP;
					}
					else if ((Time - Globalfirst_pressed_time) > LONGTAPTIME)
					{
						konb_state = 0;
					}
				}
			}
			else if (konb_state == 4)
			{
				if (pState->Pressed == 1)
				{
					if (x_temp < (pState->x))
					{
						x_temp = pState->x;
						send_msg = MSG_ADD;
					}
					else if (x_temp > (pState->x))
					{
						x_temp = pState->x;
						send_msg = MSG_SUB;
					}
					is_para_slide = 1;
				}
				else if (pState->Pressed == 0)
				{
					konb_state = 0;
					is_para_slide = 0;
				}
			}
		}
		else
		{
			if (pState->Pressed == 1)
			{
				konb_state = 1;
				x_temp = pState->x;
				Globalfirst_pressed_time = GetSysTime();
			}
			else
			{
				konb_state = 0;
			}
		}
		if (send_msg != 0xff)
		{
			if ((pState->x >= GlobalRectXY[konb_id + 7][0]) &&
				(pState->x <= GlobalRectXY[konb_id + 7][2]))
			{
				TouchUserMsg->Data.v = (pState->x - GlobalRectXY[konb_id + 7][0]) * 100 / (GlobalRectXY[konb_id + 7][2] - GlobalRectXY[konb_id + 7][0]);
				if((TouchUserMsg->Data.v) < 0)
				{
					TouchUserMsg->Data.v = 0;
				}
				else if((TouchUserMsg->Data.v) > 100)
				{
					TouchUserMsg->Data.v = 100;
				}
			}
			else if ((pState->x < GlobalRectXY[konb_id + 7][0]))
			{
				TouchUserMsg->Data.v = 0;
			}
			else if ((pState->x > GlobalRectXY[konb_id + 7][2]))
			{
				TouchUserMsg->Data.v = 100;
			}
			TouchUserMsg->MsgId = MY_MESSAGE_1 + send_msg + konb_id * 4;
			if (WM_GetActiveWindow() == hWinGlobalWork)
			{
				WM_SendMessage(hWinGlobalWork, TouchUserMsg);
			}
		}
	}
	konb_id_pre = konb_id;

	return 0;
}

static uint16_t Gain_pre;
static uint16_t GainIn_pre;
static uint16_t GainOut_pre;
static uint16_t NoCAB_Isolate_pre;
static uint16_t FS_Fun_pre[16];
static uint16_t RecSelectL_pre;
static uint16_t RecSelectR_pre;
static uint16_t BankPreSele_pre;
static uint16_t EXP2ConnectType_pre;
static uint16_t NameNumSel_pre;
static uint16_t SkinType_pre;
static uint16_t sleeptime_pre;

void GlobalDataChangeFunc(uint8_t DataIndex,uint8_t Flag)
{
	uint16_t FS_Fun;
	uint16_t Gain;
	uint16_t EXP2ConnectType;
	uint16_t SkinType;
	uint16_t sleeptime;
	uint16_t language;
	uint16_t NoCAB_Isolate;
	uint16_t NameNumSel;
	uint16_t RecSelect;

	switch (GlobalMainSelIndex)
	{
	case IO_INDEX:
	{
		if (DataIndex == KONB1_INDEX)
		{
			GetInputGain(&Gain);
			if (Flag == 1)
			{
				if (Gain > 0)
				{
					Gain--;
				}
			}
			else if (Flag == 2)
			{
				if (Gain < 40)
				{
					Gain++;
				}
			}
			SetInputGain(Gain);
		}
		else if (DataIndex == KONB2_INDEX)
		{
			GetNoCAB_Isolate(&NoCAB_Isolate);
			if (((NoCAB_Isolate >> 8) & 0x00ff) == 0)
			{
				NoCAB_Isolate |= (1 << 8);
			}
			else
			{
				NoCAB_Isolate &= ~(1 << 8);
			}
			SetNoCAB_Isolate(NoCAB_Isolate);
		}
		else if (DataIndex == KONB3_INDEX)
		{
			GetNoCAB_Isolate(&NoCAB_Isolate);
			if ((NoCAB_Isolate & 0x00ff) == 0)
			{
				NoCAB_Isolate |= (1 << 0);
			}
			else
			{
				NoCAB_Isolate &= ~(1 << 0);
			}
			SetNoCAB_Isolate(NoCAB_Isolate);
		}
		break;
	}
	case USB_INDEX:
		if (DataIndex == KONB1_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				GetUSBAudioRecSelect(0, &RecSelect);
				SetUSBAudioRecSelect(0, !RecSelect);
			}
			else
			{
				GetUSBOut_Gain(&Gain);
				if (Flag == 1)
				{
					if (Gain > 0)
					{
						Gain--;
					}
				}
				else if (Flag == 2)
				{
					if (Gain < 26)
					{
						Gain++;
					}
				}
				SetUSBOut_Gain(Gain);
			}
		}
		else if (DataIndex == KONB2_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				GetUSBAudioRecSelect(1, &RecSelect);
				SetUSBAudioRecSelect(1, !RecSelect);
			}
		}
		else if (DataIndex == KONB3_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				GetUSB_INGain(&Gain);
				if (Flag == 1)
				{
					if (Gain > 0)
					{
						Gain--;
					}
				}
				else if (Flag == 2)
				{
					if (Gain < 40)
					{
						Gain++;
					}
				}
				SetUSB_INGain(Gain);
			}
		}
		break;
	case EXP2FS_INDEX:
		GetEXP2ConnectType(&EXP2ConnectType);
		if (DataIndex == KONB1_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				if (Flag == 1)
				{
					if (EXP2ConnectType > 0)
					{
						EXP2ConnectType--;
					}
				}
				else if (Flag == 2)
				{
					if (EXP2ConnectType < 2)
					{
						EXP2ConnectType++;
					}
				}
				SetEXP2ConnectType(EXP2ConnectType);
			}
			else if (GlobalSecondPage == 1)
			{
				if (EXP2ConnectType != 0)
				{
				}
			}
		}
		else if (DataIndex == KONB2_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				if (EXP2ConnectType != 0)
				{
					GetFS_Fun(FSNUM_LFSTAP, &FS_Fun);
					if (Flag == 1)
					{
						if (FS_Fun > 0)
						{
							FS_Fun--;
						}
					}
					else if (Flag == 2)
					{
						if (FS_Fun < (FS_MAX_FUN - 1))
						{
							FS_Fun++;
						}
					}
					SetFS_Fun(FSNUM_LFSTAP, FS_Fun);
				}
			}
		}
		else if (DataIndex == KONB3_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				if (EXP2ConnectType == 2)
				{
					GetFS_Fun(FSNUM_RFSTAP, &FS_Fun);
					if (Flag == 1)
					{
						if (FS_Fun > 0)
						{
							FS_Fun--;
						}
					}
					else if (Flag == 2)
					{
						if (FS_Fun < (FS_MAX_FUN - 1))
						{
							FS_Fun++;
						}
					}
					SetFS_Fun(FSNUM_RFSTAP, FS_Fun);
				}
			}
		}
		break;
	case DISPLAY_INDEX:
		if (DataIndex == KONB1_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				GetNameNumSel(&NameNumSel);
				if (NameNumSel == 0)
				{
					NameNumSel = 1;
				}
				else
				{
					NameNumSel = 0;
				}
				SetNameNumSel(NameNumSel);
			}
			else
			{
				sleeptime = GetSleepTime();
				if (Flag == 1)
				{
					if (sleeptime > 0)
					{
						sleeptime--;
					}
				}
				else if (Flag == 2)
				{
					if (sleeptime < 8)
					{
						sleeptime++;
					}
				}
				SetSleepTime(sleeptime);
			}
		}
		else if (DataIndex == KONB2_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				uint8_t languageNum = GetCurrentLanguageNum();
				Getlanguagetype(&language);

				if (Flag == 1)
				{
					if (language > 0)
					{
						language--;
					}
				}
				else if (Flag == 2)
				{
					if (language < (LANGUAGE_NUM - 1))
					{
						language++;
					}
				}

				if (language >= languageNum)
				{
					language = languageNum-1;
				}
				Setlanguagetype(language);
			}
		}
		else if (DataIndex == KONB3_INDEX)
		{
			if (GlobalSecondPage == 0)
			{
				GetSkin(&SkinType);
				if (Flag == 1)
				{
					if (SkinType > 0)
					{
						SkinType--;
					}
				}
				else if (Flag == 2)
				{
					if (SkinType < (SKINCOLOR_NUM - 1))
					{
						SkinType++;
					}
				}
				SetSkin(SkinType);
				ChangeSkin(SkinType);
			}
		}
		break;
	default:
		break;
	}
}

void GlobalLanguageLockAreaRefreshFunc(void)
{
	uint16_t language;
	Getlanguagetype(&language);
	uint8_t languageNum = GetCurrentLanguageNum();

	if (language >= languageNum)
	{
		language = languageNum-1;
	}
	Setlanguagetype(language);
}

static void _cbDialog(WM_MESSAGE * pMsg)
{
	WM_HWIN hItem;
	int NCode;
	int Id;
	uint8_t i;
	uint8_t *Versions;
	uint16_t EXP2ConnectType;
	uint16_t NoCAB_Isolate;
	uint16_t NameNumSel;
	uint16_t FS_Fun;
	uint16_t RecSelect;
	uint16_t Gain;
	uint16_t skintypenum;
	uint16_t sleeptime;
	uint8_t FocusIndex;
	uint16_t language;

	switch (pMsg->MsgId)
	{
	case WM_INIT_DIALOG:
	{
		hItem = pMsg->hWin;
		WINDOW_SetBkColor(hItem, SetUserColor(COLOR_BK));

		hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_0);
		BUTTON_SetFont(hItem, &GUI_Fontmp100ENCNRegular34);
		BUTTON_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
		BUTTON_SetText(hItem, LoadString(STATIC_STR_BACK));
		BUTTON_SetSkin(hItem, _DrawSkinFlex_TitleBTN);

		hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_METRONOME);
		BUTTON_SetText(hItem, MetronomeText()->title);
		BUTTON_SetFont(hItem, &GUI_Fontmp100ENCNRegular34);
		BUTTON_SetSkin(hItem, _DrawSkinFlex_TitleBTN);

		hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_11);
		BUTTON_SetFont(hItem, &GUI_Fontmp100ENCNRegular34);
		BUTTON_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
		BUTTON_SetText(hItem, "");
		hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_12);
		BUTTON_SetFont(hItem, &GUI_Fontmp100ENCNRegular34);
		BUTTON_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
		BUTTON_SetText(hItem, "");

		for (i = 0; i < 6; i++)
		{
			hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_1 + i);
			BUTTON_SetBitmap(hItem, BUTTON_BI_UNPRESSED, GlobalBitmap[i]);
			BUTTON_SetBitmap(hItem, BUTTON_BI_PRESSED, GlobalBitmap[i]);
			BUTTON_SetText(hItem, LoadString(GlobalText[i]));
			BUTTON_SetSkin(hItem, _DrawSkinFlex_BTN);
		}

		hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_13);
		BUTTON_SetBitmap(hItem, BUTTON_BI_UNPRESSED, &bmcopyright_sign);
		BUTTON_SetBitmap(hItem, BUTTON_BI_PRESSED, &bmcopyright_sign);
		WM_HideWindow(hItem);

		hItem = WM_GetDialogItem(pMsg->hWin, ID_TEXT_0);
		TEXT_SetTextAlign(hItem, GUI_TA_HCENTER | GUI_TA_VCENTER);
		TEXT_SetTextColor(hItem, SetUserColor(COLOR_TEXT_LIGHT));
		TEXT_SetText(hItem, LoadString(STATIC_STR_MAIN_GLOBAL));
		TEXT_SetFont(hItem, &GUI_Fontmp100ENCNRegular34);

		for (i = 0; i < 3; i++)
		{
			hItem = WM_GetDialogItem(pMsg->hWin, ID_TEXT_1 + i);
			TEXT_SetTextAlign(hItem, GUI_TA_HCENTER | GUI_TA_VCENTER);
			TEXT_SetTextColor(hItem, SetUserColor(COLOR_TEXT_LIGHT));
			TEXT_SetFont(hItem, &GUI_Fontmp100ENCNRegular30);
		}
		for (i = 0; i < 3; i++)
		{
			hItem = WM_GetDialogItem(pMsg->hWin, ID_PROGBAR_0 + i);
			PROGBAR_SetFont(hItem, &GUI_Fontmp100ENCNRegular30);
		}

		char str[120];
		Versions = GetVersions1();

		hItem = WM_GetDialogItem(pMsg->hWin, ID_TEXT_7);
		TEXT_SetTextAlign(hItem, GUI_TA_LEFT | GUI_TA_VCENTER);
		TEXT_SetTextColor(hItem, SetUserColor(COLOR_TEXT_LIGHT));
		TEXT_SetFont(hItem, &GUI_Fontmp100ENCNRegular30);
		strcpy(str, LoadString(STATIC_STR_GLOBAL_ABOUT_FIRMWARE));
		strcat(str, (char *)Versions);
		TEXT_SetText(hItem, str);
		WM_HideWindow(hItem);

		hItem = WM_GetDialogItem(pMsg->hWin, ID_TEXT_8);
		TEXT_SetTextAlign(hItem, GUI_TA_LEFT | GUI_TA_VCENTER);
		TEXT_SetTextColor(hItem, SetUserColor(COLOR_TEXT_LIGHT));
		TEXT_SetFont(hItem, &GUI_Fontmp100ENCNRegular30);
		strcpy(str, LoadString(STATIC_STR_GLOBAL_ABOUT_1));
		strcat(str, (char *)LoadString(STATIC_STR_GLOBAL_ABOUT_2));
		strcat(str, (char *)LoadString(STATIC_STR_GLOBAL_ABOUT_3));
		TEXT_SetText(hItem, str);
		WM_HideWindow(hItem);
	}
	break;
	case WM_PAINT:
		GlobalFocusFunc(GlobalMainSelIndex);
		break;
	case WM_NOTIFY_PARENT:
		if (hWinMetronomePanel)
		{
			break;
		}
		Id = WM_GetId(pMsg->hWinSrc);
		NCode = pMsg->Data.v;
		switch (Id)
		{
		case ID_BUTTON_METRONOME:
			if (NCode == WM_NOTIFICATION_RELEASED)
			{
				metronomePanelRequested = 1;
			}
			break;
		case ID_BUTTON_0:
			switch (NCode)
			{
			case WM_NOTIFICATION_CLICKED:
				break;
			case WM_NOTIFICATION_RELEASED:
				GLOBAL_BackState = NORMAL_WORKING_STATE;
				break;
			}
			break;
		case ID_BUTTON_1:
		case ID_BUTTON_2:
		case ID_BUTTON_3:
		case ID_BUTTON_4:
		case ID_BUTTON_5:
		case ID_BUTTON_6:
			switch (NCode)
			{
			case WM_NOTIFICATION_CLICKED:
				break;
			case WM_NOTIFICATION_RELEASED:
				GlobalSecondPage = 0;
				GlobalMainSelIndex = Id - ID_BUTTON_1;
				if (GlobalMainSelIndex == FACTORY_RST_INDEX)
				{
					GLOBAL_BackState = FACTORY_RESET_STATE;
				}
				break;
			}
			break;
		case ID_BUTTON_11:
			switch (NCode)
			{
			case WM_NOTIFICATION_CLICKED:
				break;
			case WM_NOTIFICATION_RELEASED:
				if (GlobalSecondPage > 0)
				{
					GlobalSecondPage--;
				}
				break;
			}
			break;
		case ID_BUTTON_12:
			switch (NCode)
			{
			case WM_NOTIFICATION_CLICKED:
				break;
			case WM_NOTIFICATION_RELEASED:
			{
				switch (GlobalMainSelIndex)
				{
				case USB_INDEX:
					if (GlobalSecondPage == 0)
					{
						GlobalSecondPage++;
					}
					break;
				case DISPLAY_INDEX:
					if (GlobalSecondPage == 0)
					{
						GlobalSecondPage++;
					}
					break;
				default:
					break;
				}
			}
			break;
			}
			break;
		}
		break;

	case MY_MESSAGE_1:
	case MY_MESSAGE_5:
	case MY_MESSAGE_9:
		if ((GlobalMainSelIndex == ABOUT_INDEX) || (GlobalMainSelIndex == FACTORY_RST_INDEX))
		{
			break;
		}
		if (pMsg->MsgId == MY_MESSAGE_1)
		{
			FocusIndex = KONB1_INDEX;
			Global_touchClickMsg.leftPointX = 109;
		}
		else if (pMsg->MsgId == MY_MESSAGE_5)
		{
			FocusIndex = KONB2_INDEX;
			Global_touchClickMsg.leftPointX = 310;
		}
		else if (pMsg->MsgId == MY_MESSAGE_9)
		{
			FocusIndex = KONB3_INDEX;
			Global_touchClickMsg.leftPointX = 512;
		}

		Global_touchClickMsg.curPlaceX = GlobalState.x;
		Global_touchClickMsg.touchLength = 180;
		uint8_t touchClickChangeSta;
		if ((Global_touchClickMsg.curPlaceX - Global_touchClickMsg.leftPointX) > (Global_touchClickMsg.touchLength / 2)){
			touchClickChangeSta = 2;
		} else {
			touchClickChangeSta = 1;
		}
		GlobalDataChangeFunc(FocusIndex, touchClickChangeSta);
		break;
	case MY_MESSAGE_2:
	case MY_MESSAGE_6:
	case MY_MESSAGE_10:
		break;
	case MY_MESSAGE_3:
	case MY_MESSAGE_4:
	case MY_MESSAGE_7:
	case MY_MESSAGE_8:
	case MY_MESSAGE_11:
	case MY_MESSAGE_12:
		if ((GlobalMainSelIndex == ABOUT_INDEX) || (GlobalMainSelIndex == FACTORY_RST_INDEX))
		{
			break;
		}
		if ((pMsg->MsgId == MY_MESSAGE_3) || (pMsg->MsgId == MY_MESSAGE_4))
		{
			FocusIndex = KONB1_INDEX;
		}
		if ((pMsg->MsgId == MY_MESSAGE_7) || (pMsg->MsgId == MY_MESSAGE_8))
		{
			FocusIndex = KONB2_INDEX;
		}
		if ((pMsg->MsgId == MY_MESSAGE_11) || (pMsg->MsgId == MY_MESSAGE_12))
		{
			FocusIndex = KONB3_INDEX;
		}
		switch (GlobalMainSelIndex)
		{
		case IO_INDEX:
		{
			if (FocusIndex == KONB1_INDEX)
			{
				Gain = 40 * pMsg->Data.v / 100;
				SetInputGain(Gain);
			}
			else if (FocusIndex == KONB2_INDEX)
			{
				GetNoCAB_Isolate(&NoCAB_Isolate);
				if (pMsg->Data.v > 50)
				{
					NoCAB_Isolate |= (1 << 8);
				}
				else
				{
					NoCAB_Isolate &= ~(1 << 8);
				}
				SetNoCAB_Isolate(NoCAB_Isolate);
			}
			else if (FocusIndex == KONB3_INDEX)
			{
				GetNoCAB_Isolate(&NoCAB_Isolate);
				if (pMsg->Data.v > 50)
				{
					NoCAB_Isolate |= (1 << 0);
				}
				else
				{
					NoCAB_Isolate &= ~(1 << 0);
				}
				SetNoCAB_Isolate(NoCAB_Isolate);
			}
			break;
		}
		case USB_INDEX:
			if (FocusIndex == KONB1_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					if (pMsg->Data.v > 50)
					{
						RecSelect = 1;
					}
					else
					{
						RecSelect = 0;
					}
					SetUSBAudioRecSelect(0, RecSelect);
				}
				else
				{
					Gain = 26 * pMsg->Data.v / 100;
					SetUSBOut_Gain(Gain);
				}
			}
			else if (FocusIndex == KONB2_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					if (pMsg->Data.v > 50)
					{
						RecSelect = 1;
					}
					else
					{
						RecSelect = 0;
					}
					SetUSBAudioRecSelect(1, RecSelect);
				}
			}
			else if (FocusIndex == KONB3_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					Gain = 40 * pMsg->Data.v / 100;
					SetUSB_INGain(Gain);
				}
			}
			break;
		case EXP2FS_INDEX:
			GetEXP2ConnectType(&EXP2ConnectType);
			FS_Fun = (FS_L_R_MAX - 1) * pMsg->Data.v / 100;
			if (FocusIndex == KONB1_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					if (pMsg->Data.v < 25)
					{
						EXP2ConnectType = 0;
					}
					else if (pMsg->Data.v < 75)
					{
						EXP2ConnectType = 1;
					}
					else
					{
						EXP2ConnectType = 2;
					}
					SetEXP2ConnectType(EXP2ConnectType);
				}
				else if (GlobalSecondPage == 1)
				{
				}
			}
			else if (FocusIndex == KONB2_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					if (EXP2ConnectType != 0)
					{
						SetFS_Fun(FSNUM_LFSTAP, FS_Fun);
					}
				}
			}
			else if (FocusIndex == KONB3_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					if (EXP2ConnectType == 2)
					{
						SetFS_Fun(FSNUM_RFSTAP, FS_Fun);
					}
				}
			}
			break;
		case DISPLAY_INDEX:
			if (FocusIndex == KONB1_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					if (pMsg->Data.v > 50)
					{
						NameNumSel = 1;
					}
					else
					{
						NameNumSel = 0;
					}
					SetNameNumSel(NameNumSel);
				}
				else
				{
					sleeptime = pMsg->Data.v * (8) / 100;
					SetSleepTime(sleeptime);
				}
			}
			else if (FocusIndex == KONB2_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					uint8_t languageNum = GetCurrentLanguageNum();
					language = pMsg->Data.v*(languageNum-1)/100;
					Setlanguagetype(language);
				}
			}
			else if (FocusIndex == KONB3_INDEX)
			{
				if (GlobalSecondPage == 0)
				{
					skintypenum = pMsg->Data.v * (SKINCOLOR_NUM - 1) / 100;
					SetSkin(skintypenum);
				}
			}
			break;
		default:
			break;
		}
		break;
	default:
		WM_DefaultProc(pMsg);
		break;
	}
}

static WM_HWIN CreateGlobalWorkWindow(void)
{
	GUI_UC_SetEncodeUTF8();
	hWinGlobalWork = GUI_CreateDialogBox(_aDialogCreate, GUI_COUNTOF(_aDialogCreate), _cbDialog, WM_HBKWIN, 0, 0);
	return hWinGlobalWork;
}

void GlobalWork1ms(void)
{
	WM_HWIN hItem;
	uint8_t i;
	uint16_t Gain;
	uint16_t NoCAB_Isolate;
	uint16_t FS_Fun;
	uint16_t RecSelect;
	uint16_t EXP2ConnectType;
	uint16_t NameNumSel;
	uint16_t language;
	uint16_t SkinType;
	char str[120];
	uint8_t *Versions;
	uint16_t sleeptime;

	WM_SelectWindow(hWinGlobalWork);
	if (!hWinMetronomePanel)
	{
		GlobalTouchUserFunc(&GlobalState);
	}

	if (GlobalMainSelIndex != GlobalMainSelIndex_pre)
	{
		GlobalRedrawFlag = 1;
		WM_InvalidateWindow(hWinGlobalWork);
	}
	if (GlobalMainSelIndex == IO_INDEX)
	{
		GetInputGain(&Gain);
		if ((Gain_pre != Gain))
		{
			Gain_pre = Gain;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		GetNoCAB_Isolate(&NoCAB_Isolate);
		if ((NoCAB_Isolate_pre != NoCAB_Isolate))
		{
			NoCAB_Isolate_pre = NoCAB_Isolate;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
	}
	if (GlobalMainSelIndex == USB_INDEX)
	{
		GetUSBAudioRecSelect(0, &RecSelect);
		if (RecSelectL_pre != RecSelect)
		{
			RecSelectL_pre = RecSelect;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		GetUSBAudioRecSelect(1, &RecSelect);
		if (RecSelectR_pre != RecSelect)
		{
			RecSelectR_pre = RecSelect;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		GetUSB_INGain(&Gain);
		if ((GainIn_pre != Gain))
		{
			GainIn_pre = Gain;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		GetUSBOut_Gain(&Gain);
		if ((GainOut_pre != Gain))
		{
			GainOut_pre = Gain;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 1;
		}
	}
	if (GlobalMainSelIndex == EXP2FS_INDEX)
	{
		GetEXP2ConnectType(&EXP2ConnectType);
		if ((EXP2ConnectType_pre != EXP2ConnectType))
		{
			EXP2ConnectType_pre = EXP2ConnectType;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}

		GetFS_Fun(11, &FS_Fun);
		if (FS_Fun_pre[11] != FS_Fun)
		{
			FS_Fun_pre[11] = FS_Fun;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		GetFS_Fun(13, &FS_Fun);
		if (FS_Fun_pre[13] != FS_Fun)
		{
			FS_Fun_pre[13] = FS_Fun;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
	}
	if (GlobalMainSelIndex == DISPLAY_INDEX)
	{
		GetNameNumSel(&NameNumSel);
		if ((NameNumSel_pre != NameNumSel))
		{
			NameNumSel_pre = NameNumSel;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		Getlanguagetype(&language);
		if ((language_pre != language))
		{
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 0;
		}
		sleeptime = GetSleepTime();
		if (sleeptime_pre != sleeptime)
		{
			sleeptime_pre = sleeptime;
			GlobalRedrawFlag = 1;
			GlobalSecondPage = 1;
		}
	}
	if (GlobalSecondPage != GlobalSecondPage_pre)
	{
		GlobalRedrawFlag = 1;
	}
	Getlanguagetype(&language);
	if (language != language_pre)
	{
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_METRONOME);
		BUTTON_SetText(hItem, MetronomeText()->title);
		if (hWinMetronomePanel)
		{
			LocalizeMetronomePanel(hWinMetronomePanel);
			if (hWinMetronomeDots)
				WM_InvalidateWindow(hWinMetronomeDots);
		}
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_0);
		BUTTON_SetText(hItem, LoadString(STATIC_STR_BACK));
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_0);
		TEXT_SetText(hItem, LoadString(STATIC_STR_MAIN_GLOBAL));

		Versions = GetVersions1();

		hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_7);
		strcpy(str, LoadString(STATIC_STR_GLOBAL_ABOUT_FIRMWARE));
		strcat(str, (char *)Versions);
		TEXT_SetText(hItem, str);

		hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_8);
		strcpy(str, LoadString(STATIC_STR_GLOBAL_ABOUT_1));
		strcat(str, (char *)LoadString(STATIC_STR_GLOBAL_ABOUT_2));
		strcat(str, (char *)LoadString(STATIC_STR_GLOBAL_ABOUT_3));
		TEXT_SetText(hItem, str);

		language_pre = language;
		GlobalRedrawFlag = 1;
	}
	GetSkin(&SkinType);
	if (SkinType != SkinType_pre)
	{
		ChangeSkin(SkinType);
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_0);
		WM_SetFocus(hItem);
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
		WM_SetFocus(hItem);
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
		WM_SetFocus(hItem);
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_1);
		WM_SetFocus(hItem);
		SkinType_pre = SkinType;
		GlobalRedrawFlag = 1;
	}
	if (GlobalRedrawFlag == 1)
	{
		for (i = 0; i < 6; i++)
		{
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_1 + i);
			BUTTON_SetText(hItem, LoadString(GlobalText[i]));
		}
		switch (GlobalMainSelIndex)
		{
		case IO_INDEX:
		{
			GetInputGain(&Gain);
			GetNoCAB_Isolate(&NoCAB_Isolate);

			hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
			BUTTON_SetText(hItem, "");
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
			BUTTON_SetText(hItem, "");

			hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1);
			TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_IO_INPUT));
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0);
			PROGBAR_SetMinMax(hItem, 0, 40);
			PROGBAR_SetValue(hItem, Gain);
			PROGBAR_SetText(hItem, (char *)dB[Gain]);
			PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

			hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_2);
			TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_NOCABL));
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_1);
			PROGBAR_SetMinMax(hItem, 0, 1);
			PROGBAR_SetValue(hItem, ((NoCAB_Isolate >> 8) & 0x00ff));
			if (((NoCAB_Isolate >> 8) & 0x00ff) == 0)
			{
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_OFF));
			}
			else
			{
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_ON));
			}

			PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

			hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_3);
			TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_NOCABR));
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_2);
			PROGBAR_SetMinMax(hItem, 0, 1);
			PROGBAR_SetValue(hItem, (NoCAB_Isolate & 0x00ff));
			if ((NoCAB_Isolate & 0x00ff) == 0)
			{
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_OFF));
			}
			else
			{
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_ON));
			}
			PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
		}
		break;
		case USB_INDEX:
		{
			if (GlobalSecondPage == 0)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
				BUTTON_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
				BUTTON_SetText(hItem, ">");

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_LEFT));
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0);
				GetUSBAudioRecSelect(0, &RecSelect);
				PROGBAR_SetMinMax(hItem, 0, 1);
				PROGBAR_SetValue(hItem, RecSelect);
				if (RecSelect == 0)
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_DRY));
				else
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_EFFECTE));
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_2);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_RIGHT));
				GetUSBAudioRecSelect(1, &RecSelect);

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_1);
				PROGBAR_SetMinMax(hItem, 0, 1);
				PROGBAR_SetValue(hItem, RecSelect);
				if (RecSelect == 0)
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_DRY));
				else
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_EFFECTE));
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_3);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_USB_LEVEL));
				GetUSB_INGain(&Gain);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_2);
				PROGBAR_SetMinMax(hItem, 0, 40);
				PROGBAR_SetValue(hItem, Gain);
				PROGBAR_SetText(hItem, dB[Gain]);
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
			}
			else
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
				BUTTON_SetText(hItem, "<");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
				BUTTON_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_MONITOR_LEVEL));
				GetUSBOut_Gain(&Gain);

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0);
				PROGBAR_SetMinMax(hItem, 0, 26);
				PROGBAR_SetValue(hItem, Gain);
				PROGBAR_SetText(hItem, dB[Gain]);
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_2);
				TEXT_SetText(hItem, " ");

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_1);
				PROGBAR_SetValue(hItem, 0);
				PROGBAR_SetText(hItem, "");

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_3);
				TEXT_SetText(hItem, " ");

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_2);
				PROGBAR_SetValue(hItem, 0);
				PROGBAR_SetText(hItem, "");
			}
		}
		break;
		case EXP2FS_INDEX:
		{
			GetEXP2ConnectType(&EXP2ConnectType);
			if (GlobalSecondPage == 0)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
				BUTTON_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
				BUTTON_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_EXP2_MODE));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0);
				PROGBAR_SetMinMax(hItem, 0, 2);
				PROGBAR_SetValue(hItem, EXP2ConnectType);
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_EXP + EXP2ConnectType));
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_2);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_FS_3TAP));
				GetFS_Fun(FSNUM_LFSTAP, &FS_Fun);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_1);
				if (EXP2ConnectType == 0)
				{
					PROGBAR_SetValue(hItem, 0);
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_NONE));
					PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_DARK));
				}
				else
				{
					PROGBAR_SetMinMax(hItem, 0, FS_L_R_MAX - 1);
					PROGBAR_SetValue(hItem, FS_Fun);
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_EXP2FS_CTRL1 + FS_Fun));
					PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
				}

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_3);

				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_FS_4TAP));

				GetFS_Fun(FSNUM_RFSTAP, &FS_Fun);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_2);
				if (EXP2ConnectType != 2)
				{
					PROGBAR_SetValue(hItem, 0);
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_NONE));
					PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_DARK));
				}
				else
				{
					PROGBAR_SetMinMax(hItem, 0, FS_L_R_MAX - 1);
					PROGBAR_SetValue(hItem, FS_Fun);
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_EXP2FS_CTRL1 + FS_Fun));
					PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
				}
			}
		}
		break;
		case DISPLAY_INDEX:
		{
			if (GlobalSecondPage == 0)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
				BUTTON_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
				BUTTON_SetText(hItem, ">");

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1);
				TEXT_SetText(hItem, LoadString(STATIC_STR_DISPLAYMODE));
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0);
				GetNameNumSel(&NameNumSel);
				PROGBAR_SetMinMax(hItem, 0, 1);
				PROGBAR_SetValue(hItem, NameNumSel);
				if (NameNumSel == 0)
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_MODE1));
				else
					PROGBAR_SetText(hItem, LoadString(STATIC_STR_MODE2));
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_2);
				TEXT_SetText(hItem, LoadString(STATIC_STR_LANGUAGE));
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_1);
				Getlanguagetype(&language);
				uint8_t languageNum = GetCurrentLanguageNum();

				PROGBAR_SetMinMax(hItem, 0, LANGUAGE_NUM - 1);
				PROGBAR_SetValue(hItem, language);
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_LANGUAGETYPE));

				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));

				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_3);
				TEXT_SetText(hItem, LoadString(STATIC_STR_COLOR));
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_2);

				GetSkin(&SkinType);
				PROGBAR_SetText(hItem, LoadString(STATIC_STR_COLOR_GOLD + SkinType));
				PROGBAR_SetMinMax(hItem, 0, 6);
				PROGBAR_SetValue(hItem, SkinType);
				PROGBAR_SetTextColor(hItem, 0, SetUserColor(COLOR_TEXT_LIGHT));
			}
			else
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
				BUTTON_SetText(hItem, "<");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
				BUTTON_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1);
				TEXT_SetText(hItem, LoadString(STATIC_STR_GLOBAL_DISPLAYTIME));
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0);
				PROGBAR_SetMinMax(hItem, 0, 8);
				sleeptime = GetSleepTime();
				PROGBAR_SetValue(hItem, sleeptime);
				strcpy(str, TimeStr[sleeptime]);
				if (sleeptime == 0)
				{
					strcat(str, LoadString(STATIC_STR_GLOBAL_ALWAYSON));
				}
				else
				{
					strcat(str, LoadString(STATIC_STR_GLOBAL_MIN));
				}

				PROGBAR_SetText(hItem, str);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_2);
				TEXT_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_1);
				PROGBAR_SetValue(hItem, 0);
				PROGBAR_SetText(hItem, "");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_3);
				TEXT_SetText(hItem, " ");
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_2);
				PROGBAR_SetValue(hItem, 0);
				PROGBAR_SetText(hItem, "");
			}
		}
		break;
		case ABOUT_INDEX:
		case FACTORY_RST_INDEX:
		{
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_11);
			BUTTON_SetText(hItem, "");
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_12);
			BUTTON_SetText(hItem, "");
		}
		break;
		default:
			break;
		}
	}

	if ((GlobalMainSelIndex != GlobalMainSelIndex_pre))
	{
		if ((GlobalMainSelIndex == ABOUT_INDEX) || (GlobalMainSelIndex == FACTORY_RST_INDEX))
		{
			for (i = 0; i < 3; i++)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1 + i);
				WM_HideWindow(hItem);
			}
			for (i = 0; i < 3; i++)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0 + i);
				WM_HideWindow(hItem);
			}
			if (GlobalMainSelIndex == ABOUT_INDEX)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_7);
				WM_ShowWindow(hItem);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_8);
				WM_ShowWindow(hItem);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_13);
				WM_ShowWindow(hItem);
			}
			else
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_7);
				WM_HideWindow(hItem);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_8);
				WM_HideWindow(hItem);
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_13);
				WM_HideWindow(hItem);
			}
		}
		else
		{
			for (i = 0; i < 3; i++)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_1 + i);
				WM_ShowWindow(hItem);
			}
			for (i = 0; i < 3; i++)
			{
				hItem = WM_GetDialogItem(hWinGlobalWork, ID_PROGBAR_0 + i);
				WM_ShowWindow(hItem);
			}
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_13);
			WM_HideWindow(hItem);
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_7);
			WM_HideWindow(hItem);
			hItem = WM_GetDialogItem(hWinGlobalWork, ID_TEXT_8);
			WM_HideWindow(hItem);
		}
	}

	GlobalRedrawFlag = 0;
	GlobalMainSelIndex_pre = GlobalMainSelIndex;
	GlobalSecondPage_pre = GlobalSecondPage;

	Wah_ONOFF();
	GUI_Exec();

	if (GLOBAL_BackState != GLOBAL_WORK_STATE)
	{
		StateSele(GLOBAL_BackState);
		GLOBAL_BackState = GLOBAL_WORK_STATE;
	}
	else if (metronomePanelRequested && !hWinMetronomePanel)
	{
		/* Create and close the child outside emWin's notification callback. */
		hWinMetronomePanel = GUI_CreateDialogBox(metronomePanelWidgets,
			GUI_COUNTOF(metronomePanelWidgets), MetronomePanelCallback, hWinGlobalWork, 0, 0);
		if (!hWinMetronomePanel)
		{
			metronomePanelRequested = 0;
		}
	}
	else if (!metronomePanelRequested)
	{
		CloseMetronomePanel();
	}
	else
	{
		ServiceMetronomePanel();
	}
}

void GlobalWorkInit(void)
{
	uint8_t i;

	GlobalMainSelIndex = 0;
	GlobalMainSelIndex_pre = 0;
	GlobalSecondPage = 0;
	GlobalRedrawFlag = 1;

	para_rect.x0 = GlobalRectXY[7][0];
	para_rect.y0 = GlobalRectXY[7][1];
	para_rect.x1 = GlobalRectXY[9][2];
	para_rect.y1 = GlobalRectXY[9][3];

	for (i = 0; i < 16; i++)
	{
		GetFS_Fun(i, &FS_Fun_pre[i]);
	}

	Getlanguagetype(&language_pre);
	GetInputGain(&Gain_pre);
	GetNoCAB_Isolate(&NoCAB_Isolate_pre);
	GetUSBAudioRecSelect(0, &RecSelectL_pre);
	GetUSBAudioRecSelect(1, &RecSelectR_pre);
	GetUSB_INGain(&GainIn_pre);
	GetUSBOut_Gain(&GainOut_pre);
	GetEXP2ConnectType(&EXP2ConnectType_pre);
	GetBankPreSeleFlag(&BankPreSele_pre);
	GetNameNumSel(&NameNumSel_pre);
	Getlanguagetype(&language_pre);
	GlobalLanguageLockAreaRefreshFunc();

	sleeptime_pre = GetSleepTime();
	CreateGlobalWorkWindow();
	GUI_Exec();
}

void GlobalWorkDeInit(void)
{
	metronomePanelRequested = 0;
	CloseMetronomePanel();
	GUI_EndDialog(hWinGlobalWork, 0);
}

uint32_t GlobalWorkProcess(void * Message, uint8_t flag)
{
	t_msg *msg = ((t_msg *)Message);

	if (msg->u64.type == TOUCH_TYPE)
	{
		GlobalState.x = ((int)(msg->u64.time & 0x0000ffff));
		GlobalState.y = 480 - (int)(msg->u64.time >> 16);
		GlobalState.Pressed = msg->u64.val;
		GlobalState.Layer = msg->u64.spec;

		if (is_para_slide)
		{
			force_point_locate_in_rect((uint32_t *)&(GlobalState.x), (uint32_t *)&(GlobalState.y), para_rect.x0, para_rect.y0, para_rect.x1, para_rect.y1);
		}

		GUI_TOUCH_StoreStateEx(&GlobalState);
	}
	else if (msg->u64.type == ADC_TYPE)
	{
		if (msg->u64.id == EXPADC2_4)
		{
			EXPProcess(GetADVal(EXPADC2_4), 1);
		}
		else if (msg->u64.id == VOL_ADC0_3)
		{
			SetGlobalVol(msg->u64.spec);	
		}
		else
		{
			return 0;
		}
		return 1;
	}

	EXP_Process(msg);
	FS_Process(msg);

	return 0;
}
