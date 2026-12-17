/*
 * 显示全局设置菜单并处理设备设置的调整。
 * Displays the global settings menu and handles changes to device settings.
 */

#include "global_settings.h"
#include "WM.h"
#include "dsp_realtime_control.h"
#include "../../../Components/Metronome/practice_statistics.h"
#include "../../../Components/Metronome/practice_palm_cue.h"

static uint8_t is_para_slide = 0;
static GUI_RECT para_rect;

static WM_HWIN CreateGlobalWorkWindow(void);
static WM_HWIN hWinGlobalWork;
static WM_HWIN hWinPracticeLab;
static WM_HWIN hWinMetronomePanel;
static WM_HWIN hWinMetronomeDots;
static WM_HWIN hWinMetronomeAnalysis;
static WM_HWIN hWinMetronomeTraining;
static WM_HWIN hWinMetronomePicker;
static WM_HWIN hWinPracticeDetails;
static WM_HWIN hWinPracticeCalibration;
static uint8_t practiceDetailsRequested; /* 1 Info, 2 Statistics. */
static MetronomeTelemetry metronomeLive = {.position = METRONOME_POSITION_INVALID};
static uint8_t metronomeDotBeats;
static uint8_t metronomeDotSubdivisions;
static uint8_t metronomeDotAccent;
static uint8_t practiceLabRequested;
static uint8_t metronomePanelRequested;
static uint8_t metronomeToggleRequested;
static uint8_t bendRecaptureRequested;
static uint16_t bendTarget = METRONOME_BEND_DEFAULT_TARGET; /* RAM only. */
static uint8_t metronomePanelDirty;
static uint8_t metronomeRunning;
static uint8_t metronomeLinkError;
static uint8_t metronomePollMissed;
static MetronomeSettings metronomeSent;
static uint32_t practiceTakeId;
static uint8_t practiceResetConfirm;
static uint32_t metronomeLastSend;
static uint8_t metronomeTrainingRequested;
static MetronomeTraining metronomeDraft;
static int8_t pickingOffsetMs; /* RAM only; zero until measured. */
static uint8_t palmMutedMax, palmOpenMin;
static uint8_t calibrationRequested, calibrationAction, calibrationPage, calibrationCount;
static uint8_t calibrationMutedDraft, calibrationHasMutedDraft; /* Zero is a valid muted edge. */

enum
{
	CAL_ACTION_NONE, CAL_ACTION_START, CAL_ACTION_STOP, CAL_ACTION_CLEAR, CAL_ACTION_RESTART_PALM
};
enum
{
	CAL_INTRO, CAL_MUTED_DONE, CAL_ACCEPTED, CAL_TOO_FEW, CAL_TIMING_UNSTEADY, CAL_PALM_UNSTEADY,
	CAL_PALM_SEPARATION, CAL_LINK_ERROR, CAL_CANCELED
};

enum
{
	PRACTICE_METRONOME,
	PRACTICE_SPEED_TRAINER,
	PRACTICE_SPEED_BURSTS,
	PRACTICE_PICKING_COACH,
	PRACTICE_PALM_MUTE,
	PRACTICE_EXERCISES,
	PRACTICE_SILENT_CLICK,
	PRACTICE_BEND_TRAINER,
	PRACTICE_DYNAMICS,
	PRACTICE_TILE_COUNT
};

/* Only the open mode uses the shared panel/transport. Each mode keeps its own
 * controls and applied training plan in RAM, even after leaving Global.
 */
typedef struct
{
	uint8_t bpm;
	uint8_t subdivision;
	uint8_t meter;
	uint8_t accent;
	uint8_t sound;
	uint8_t volume;
	MetronomeTraining training;
	MetronomePattern pattern;
	uint8_t exercise;
	uint8_t analysis;
} MetronomeProfile;

static const char palmMutePatterns[][METRONOME_PALM_STEPS + 1] = {"X.X.", "XXXX", "X.XX", "XX.X", ".X.X", "O.XX"};
static uint8_t palmMutePattern; /* MCU-only cue, independent of the DSP click. */
static uint8_t palmMuteStep = METRONOME_POSITION_INVALID;

static MetronomeProfile metronomeProfiles[PRACTICE_TILE_COUNT] = {
	[PRACTICE_METRONOME] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT},
	[PRACTICE_SPEED_TRAINER] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT,
		/* A zero max_bpm uses the firmware's 250 BPM ceiling. */
		.training = {.mode = METRONOME_RAMP_MEASURES, .interval = 4, .step = 3}},
	[PRACTICE_SPEED_BURSTS] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT,
		.pattern = {.mode = METRONOME_PATTERN_BURSTS, .rest_index = 1}},
	[PRACTICE_PICKING_COACH] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT,
		.analysis = METRONOME_ANALYSIS_PICKING, .training.lead_in = 1},
	[PRACTICE_PALM_MUTE] = {.bpm = 120, .subdivision = 3, .meter = 1, .accent = 1,
		.volume = METRONOME_VOLUME_DEFAULT, .training.lead_in = 1, .analysis = METRONOME_ANALYSIS_PALM},
	[PRACTICE_EXERCISES] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT},
	[PRACTICE_SILENT_CLICK] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT,
		.pattern = {.mode = METRONOME_PATTERN_SILENT_CLICK}},
	[PRACTICE_BEND_TRAINER] = {.bpm = 120, .meter = 1, .analysis = METRONOME_ANALYSIS_BENDS,
		.volume = METRONOME_VOLUME_DEFAULT},
	[PRACTICE_DYNAMICS] = {.bpm = 120, .meter = 1, .accent = 1, .volume = METRONOME_VOLUME_DEFAULT,
		.analysis = METRONOME_ANALYSIS_DYNAMICS, .training.lead_in = 1}
};
static uint8_t metronomeMode;
static PracticeStatistics practiceStatistics[PRACTICE_TILE_COUNT]; /* One summary per practice mode. */

static int PracticeHasCountIn(void)
{
	return metronomeMode == PRACTICE_PICKING_COACH || metronomeMode == PRACTICE_PALM_MUTE ||
		metronomeMode == PRACTICE_DYNAMICS;
}

static int PracticeTileAvailable(int tile)
{
	return tile >= 0 && tile < PRACTICE_TILE_COUNT;
}

/* A picker choice updates only the draft until Apply (for training fields). */
enum
{
	METRO_PICK_NONE,
	METRO_PICK_METER,
	METRO_PICK_SUBDIVISION,
	METRO_PICK_SOUND,
	METRO_PICK_ACCENT,
	METRO_PICK_BURST,
	METRO_PICK_REST,
	METRO_PICK_EXERCISE,
	METRO_PICK_INTERVAL,
	METRO_PICK_STEP,
	METRO_PICK_CAP,
	METRO_PICK_DURATION,
	METRO_PICK_LEAD
};
static uint8_t metronomePickerRequested;
static uint8_t metronomePicker;
static uint8_t metronomePickerValue;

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
#define ID_BUTTON_PRACTICE_LAB (GUI_ID_USER + 0x19)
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
#define ID_BUTTON_METRONOME_TRAINING (GUI_ID_USER + 0x28)
#define ID_WINDOW_METRO_TRAINING (GUI_ID_USER + 0x29)
#define ID_METRO_TRAINING_BACK (GUI_ID_USER + 0x2A)
#define ID_METRO_MODE_FIRST (GUI_ID_USER + 0x2B)
#define ID_METRO_FIELD_FIRST (GUI_ID_USER + 0x2E)
#define ID_METRO_TRAINING_APPLY (GUI_ID_USER + 0x33)
#define ID_WINDOW_METRO_PICKER (GUI_ID_USER + 0x34)
#define ID_METRO_OPTION_FIRST (GUI_ID_USER + 0x35)
#define ID_METRO_PICKER_CANCEL (GUI_ID_USER + 0x3A)
#define ID_METRO_NUMBER_MINUS (GUI_ID_USER + 0x3B)
#define ID_METRO_NUMBER_MINUS1 (GUI_ID_USER + 0x3C)
#define ID_METRO_NUMBER_PLUS1 (GUI_ID_USER + 0x3D)
#define ID_METRO_NUMBER_PLUS (GUI_ID_USER + 0x3E)
#define ID_METRO_NUMBER_ACCEPT (GUI_ID_USER + 0x3F)
#define ID_WINDOW_PRACTICE_LAB (GUI_ID_USER + 0x40)
#define ID_PRACTICE_LAB_BACK (GUI_ID_USER + 0x41)
#define ID_PRACTICE_TILE_FIRST (GUI_ID_USER + 0x42)
#define ID_BEND_TARGET (ID_PRACTICE_TILE_FIRST + PRACTICE_TILE_COUNT)
#define ID_BEND_RECAPTURE (ID_BEND_TARGET + 1)
#define ID_STATS_RESET (ID_BEND_RECAPTURE + 1)
#define ID_STATS_CANCEL (ID_STATS_RESET + 1)
#define ID_PRACTICE_TIMER (ID_STATS_CANCEL + 1)
#define ID_PRACTICE_VOLUME (ID_PRACTICE_TIMER + 1)
#define ID_PRACTICE_STATS (ID_PRACTICE_VOLUME + 1)
#define ID_PRACTICE_INFO (ID_PRACTICE_STATS + 1)
#define ID_EXERCISE_OPTION_FIRST (ID_PRACTICE_INFO + 1)
#define ID_PALM_PATTERN_FIRST (ID_EXERCISE_OPTION_FIRST + (int)GUI_COUNTOF(practiceExercises))
#define ID_PRACTICE_CALIBRATE (ID_PALM_PATTERN_FIRST + (int)GUI_COUNTOF(palmMutePatterns))
#define ID_CAL_ACTION (ID_PRACTICE_CALIBRATE + 1)
#define ID_CAL_CLEAR (ID_CAL_ACTION + 1)
#define ID_CAL_RESTART_PALM (ID_CAL_CLEAR + 1)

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
	{BUTTON_CreateIndirect, "", ID_BUTTON_PRACTICE_LAB, 520, 0, 260, 80, 0, 0x0, 0},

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
#define METRO_AMBER       0x005fb8f1u
#define METRO_AMBER_DARK  0x001c3649u
#define METRO_IDLE_DOT    0x00332b20u
#define METRO_DOT_FRAME   0x006e6353u

/* Let a stalled DSP reply time out (>50 ms) and reset (10 ms). */
#define METRO_ANALYSIS_RETRY_MS 75u
#define METRO_DOTS_X 24
#define METRO_DOTS_Y 158
#define METRO_DOTS_W 752
#define METRO_DOTS_H 109
#define METRO_SPLIT_W 369
#define METRO_ANALYSIS_X (METRO_DOTS_X + METRO_DOTS_W - METRO_SPLIT_W)

static int PracticeHasCalibration(void)
{
	return metronomeMode == PRACTICE_PICKING_COACH || metronomeMode == PRACTICE_PALM_MUTE;
}

static int MetronomeDotsWidth(void)
{
	return metronomeMode == PRACTICE_EXERCISES || (metronomeMode != PRACTICE_PALM_MUTE &&
		metronomeProfiles[metronomeMode].analysis != METRONOME_ANALYSIS_NONE) ?
		METRO_SPLIT_W : METRO_DOTS_W;
}

static const char *const metronomeMeters[] = {"3/4", "4/4", "6/4"};
/* One row per string. Keep the prototype tabs and add focused, short loops. */
static const struct
{
	const char *name[2]; /* English, Spanish. */
	const char *tab[6];
} practiceExercises[] = {
	{{"Chromatic 1-2-3-4", "Cromático 1-2-3-4"},
	 {"e|-----------------", "B|-----------------", "G|-----------------", "D|-----------------",
	  "A|---------5-6-7-8-", "E|-5-6-7-8---------"}},
	{{"Upper-string run", "Frase en agudas"},
	 {"e|---------5-7-8---", "B|-5-6-8-----------", "G|-----------------", "D|-----------------",
	  "A|-----------------", "E|-----------------"}},
	{{"Wide leap", "Salto amplio"},
	 {"e|-----------------", "B|-----------------", "G|---------5-7-----", "D|-----------------",
	  "A|-5-7-------------", "E|-----------------"}},
	{{"String crossing", "Cruce de cuerdas"},
	 {"e|-----------------", "B|-----------------", "G|-----------------", "D|---------5-7-----",
	  "A|-----5-7-----7-5-", "E|-5-7-------------"}},
	{{"3 per string", "3 por cuerda"},
	 {"e|-------------------", "B|-------------5-6-8-", "G|-------5-7-9-------", "D|-5-7-9-------------",
	  "A|-------------------", "E|-------------------"}},
	{{"String skipping", "Salto de cuerda"},
	 {"e|-----5-7-----7-5-", "B|-----------------", "G|-5-7-----7-5-----", "D|-----------------",
	  "A|-----------------", "E|-----------------"}},
	{{"Position shifts", "Cambio de posición"},
	 {"e|-3-5-7-5-5-7-9-7-", "B|-----------------", "G|-----------------", "D|-----------------",
	  "A|-----------------", "E|-----------------"}}
};

typedef struct
{
	const char *labMenu;
	const char *labTitle;
	const char *back;
	const char *tiles[PRACTICE_TILE_COUNT];
	const char *availability[2];
	const char *practiceLabels[3]; /* Burst, rest, exercise. */
	const char *phases[4]; /* Burst, rest, click, silence. */
	const char *rate;
	const char *burstLength;
	const char *silentSummary;
	const char *status[METRONOME_EXPIRED + 1];
	const char *linkError;
	const char *leadStatus;
	const char *timedStatus;
	const char *untimedStatus;
	const char *labels[4]; /* Meter, subdivision, sound, accent. */
	const char *notes[METRONOME_SUBDIVISION_COUNT];
	const char *sounds[METRONOME_SOUND_COUNT];
	const char *accent[2];
	const char *transport[2];
	const char *position;
	const char *training;
	const char *rampLabel;
	const char *modes[3];
	const char *fields[5];
	const char *choose[4];
	const char *apply;
	const char *cancel;
	const char *accept;
	const char *unlimited;
	const char *bars[2]; /* One, multiple. */
	const char *minutes[2];
	const char *leadSummary;
	const char *rampSummary;
	const char *noRampAtCap;
	const char *durationSummary;
	const char *durationLeadSummary;
	const char *unlimitedSummary;
	const char *latestAttack;
	const char *attackTiming[METRONOME_ATTACK_EXTRA + 1];
	const char *timingCounts[3]; /* On time, missed, extra. */
	const char *attackIntensity;
	const char *attackWaiting[2]; /* No signal, waiting for attack. */
	const char *bendPrompt[2]; /* Capture, then bend. */
	const char *bendStatus[METRONOME_BEND_TRACKING];
	const char *bendResult[3];
	const char *bendBase;
	const char *bendTarget;
	const char *bendRecapture;
	const char *statistics;
	const char *palmSetup;
	const char *palmLegend;
} MetronomeStrings;

static uint8_t PracticeSpanish(void)
{
	uint16_t language;
	Getlanguagetype(&language);
	return language == 3u; /* Same index as StrArr; English fallback. */
}

static const MetronomeStrings *MetronomeText(void)
{
	static const MetronomeStrings english = {
		"Practice Lab", "Practice Lab", "< BACK",
		{"Metronome", "Speed Trainer", "Speed Bursts", "Picking Coach", "Palm Mute", "Exercises",
			"Silent Click", "Bend Trainer", "Dynamics"},
		{"Available", "Not yet available"},
		{"BURST PULSES", "REST PULSES", "EXERCISE"}, {"Burst", "Rest", "Click", "Silence"},
		"%u.%u notes/s", "%u ms burst", "4 bars click / 4 bars silence",
		{"Stopped", "Waiting for DSP...", "", "", "Practice complete", "DSP lease expired"},
		"DSP link error", "Lead-in: bar %u of %u · Practice time has not started",
		"Practice · %s remaining", "Practice · No time limit",
		{"METER", "SUBDIVISION", "SOUND", "FIRST BEAT ACCENT"},
		{"Quarter", "Eighth", "Triplet", "Sixteenth"}, {"Click", "Wood", "Beep"},
		{"Off", "On · Bell"}, {"Start", "Stop"}, "Beat %u of %u · subdivision %u of %u",
		"Training", "TEMPO RAMP", {"No ramp", "By bars", "By time"},
		{"EVERY", "INCREASE", "MAX TEMPO", "DURATION", "LEAD-IN"},
		{"Choose meter", "Choose subdivision", "Choose sound", "Choose first beat accent"},
		"Apply", "Cancel", "OK", "Unlimited", {"bar", "bars"}, {"minute", "minutes"},
		"Lead-in: %s", "+%u BPM every %s, up to %u BPM", "Starting tempo is already at or above the cap",
		"Stops after %s of practice.", "Stops after %s of practice. Lead-in is not included.",
		"No practice time limit.",
		"Latest attack", {[METRONOME_ATTACK_NONE] = "No attack yet", [METRONOME_ATTACK_EARLY] = "Early",
			[METRONOME_ATTACK_ON_TIME] = "On time", [METRONOME_ATTACK_LATE] = "Late", [METRONOME_ATTACK_EXTRA] = "Extra"},
		{"On time", "Missed", "Extra"}, "Attack intensity", {"No signal", "Waiting for attack"},
		{"Play and hold one note without bending", "Bend that note toward the target"},
		{"", "Input unavailable", "No signal", "Pitch not reliable", "Checking stability..."},
		{"Below target", "In tune with target", "Above target"}, "Base", "Target", "Recapture base",
		"Statistics", "Open low E (6th string)", "X muted   O unmuted   . no attack"
	};
	static const MetronomeStrings spanish = {
		"Lab de práctica", "Laboratorio de práctica", "< ATRAS",
		{"Metrónomo", "Entrenador de velocidad", "Ráfagas de velocidad", "Técnica de púa", "Palm Mute", "Ejercicios",
			"Clic silencioso", "Entrenador de bends", "Dinámica"},
		{"Disponible", "Aún no disponible"},
		{"PULSOS DE RÁFAGA", "PULSOS DE DESCANSO", "EJERCICIO"}, {"Ráfaga", "Descanso", "Clic", "Silencio"},
		"%u,%u notas/s", "Ráfaga: %u ms", "4 compases con clic / 4 en silencio",
		{"Detenido", "Esperando al DSP...", "", "", "Práctica completada", "Control DSP caducado"},
		"Error de enlace DSP", "Cuenta previa: compás %u de %u · El tiempo aún no cuenta",
		"Práctica · Quedan %s", "Práctica · Sin límite de tiempo",
		{"COMPÁS", "SUBDIVISIÓN", "SONIDO", "ACENTO DEL PRIMER PULSO"},
		{"Negras", "Corcheas", "Tresillos", "Semicorcheas"}, {"Clic", "Madera", "Pitido"},
		{"No", "Sí · Campana"}, {"Iniciar", "Detener"}, "Pulso %u de %u · subdivisión %u de %u",
		"Entrenamiento", "SUBIDA DE TEMPO", {"Sin subida", "Por compases", "Por tiempo"},
		{"CADA", "SUBIR", "TEMPO MÁXIMO", "DURACIÓN", "CUENTA PREVIA"},
		{"Elegir compás", "Elegir subdivisión", "Elegir sonido", "Elegir acento del primer pulso"},
		"Aplicar", "Cancelar", "Aceptar", "Sin límite", {"compás", "compases"}, {"minuto", "minutos"},
		"Cuenta previa: %s", "+%u BPM cada %s, hasta %u BPM", "El tempo inicial ya alcanza o supera el máximo",
		"Se detiene a los %s de práctica.", "Se detiene a los %s de práctica. La cuenta previa no se incluye.",
		"Sin límite de tiempo de práctica.",
		"Último ataque", {[METRONOME_ATTACK_NONE] = "Sin ataques", [METRONOME_ATTACK_EARLY] = "Adelantado",
			[METRONOME_ATTACK_ON_TIME] = "A tiempo", [METRONOME_ATTACK_LATE] = "Tarde", [METRONOME_ATTACK_EXTRA] = "Extra"},
		{"A tiempo", "Omitidos", "Extra"}, "Intensidad de ataques", {"Sin señal", "Esperando ataque"},
		{"Toca y mantén una sola nota sin estirar", "Estira esa nota hasta el objetivo"},
		{"", "Entrada no disponible", "Sin señal", "Afinación no fiable", "Comprobando estabilidad..."},
		{"Falta", "Dentro de la tolerancia", "Se pasó"}, "Base", "Objetivo", "Recapturar base",
		"Estadísticas", "Mi grave al aire (6ª cuerda)", "X apagada   O sin apagar   . sin ataque"
	};
	return PracticeSpanish() ? &spanish : &english;
}

static const GUI_WIDGET_CREATE_INFO practiceLabWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_PRACTICE_LAB, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_LAB_BACK, 20, 7, 146, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_METRONOME,      24,  86, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_SPEED_TRAINER, 279,  86, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_SPEED_BURSTS,  534,  86, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_PICKING_COACH,  24, 216, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_PALM_MUTE,     279, 216, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_EXERCISES,     534, 216, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_SILENT_CLICK,   24, 346, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_BEND_TRAINER,  279, 346, 242, 116, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TILE_FIRST + PRACTICE_DYNAMICS,      534, 346, 242, 116, 0, 0, 0},
};

static const GUI_WIDGET_CREATE_INFO practiceStatisticsWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRONOME, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_BACK, 20, 7, 146, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_STATS_CANCEL, 24, 414, 368, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_STATS_RESET, 408, 414, 368, 54, 0, 0, 0},
};

static const GUI_WIDGET_CREATE_INFO practiceInfoWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRO_PICKER, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_BACK, 20, 7, 146, 54, 0, 0, 0},
};

static const GUI_WIDGET_CREATE_INFO practiceCalibrationWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRONOME, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_BACK, 20, 7, 146, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_CAL_ACTION, 24, 414, 368, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_CAL_CLEAR, 408, 414, 368, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_CAL_RESTART_PALM, 596, 7, 184, 54, 0, 0, 0},
};

#define PRACTICE_FOOTER \
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_TOGGLE, 24, 417, 160, 52, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_PRACTICE_TIMER, 194, 417, 208, 52, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_PRACTICE_VOLUME, 412, 417, 176, 52, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_PRACTICE_STATS, 598, 417, 178, 52, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_PRACTICE_INFO, 724, 7, 52, 54, 0, 0, 0}

#define PRACTICE_TEMPO_HEADER \
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRONOME, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_BACK, 20, 7, 146, 54, 0, 0, 0}, \
	{TEXT_CreateIndirect, "", ID_TEXT_METRONOME_TITLE, 171, 12, 379, 46, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "-5", ID_BUTTON_METRONOME_MINUS5, 24, 83, 97, 60, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "-1", ID_BUTTON_METRONOME_MINUS1, 131, 83, 97, 60, 0, 0, 0}, \
	{TEXT_CreateIndirect, "", ID_TEXT_METRONOME_BPM, 272, 82, 155, 62, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "+1", ID_BUTTON_METRONOME_PLUS1, 572, 83, 97, 60, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "+5", ID_BUTTON_METRONOME_PLUS5, 679, 83, 97, 60, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_TRAINING, 552, 10, 162, 48, 0, 0, 0}, \
	{BUTTON_CreateIndirect, "", ID_PRACTICE_CALIBRATE, 425, 10, 117, 48, 0, 0, 0}

static const GUI_WIDGET_CREATE_INFO metronomePanelWidgets[] =
{
	PRACTICE_TEMPO_HEADER,

	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_METER, 24, 279, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_SUBDIVISION, 407, 279, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_SOUND, 24, 347, 369, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_ACCENT, 407, 347, 369, 58, 0, 0, 0},
	PRACTICE_FOOTER,
};

static const GUI_WIDGET_CREATE_INFO palmMutePanelWidgets[] =
{
	PRACTICE_TEMPO_HEADER,
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_METER,        24, 279, 116, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_SUBDIVISION, 150, 279, 215, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_SOUND,       375, 279, 144, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_ACCENT,      529, 279, 247, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PALM_PATTERN_FIRST + 0,  24, 347, 117, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PALM_PATTERN_FIRST + 1, 151, 347, 117, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PALM_PATTERN_FIRST + 2, 278, 347, 117, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PALM_PATTERN_FIRST + 3, 405, 347, 117, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PALM_PATTERN_FIRST + 4, 532, 347, 117, 58, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_PALM_PATTERN_FIRST + 5, 659, 347, 117, 58, 0, 0, 0},
	PRACTICE_FOOTER,
};

static const GUI_WIDGET_CREATE_INFO bendPanelWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRONOME, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BUTTON_METRONOME_BACK, 20, 7, 146, 54, 0, 0, 0},
	{TEXT_CreateIndirect, "", ID_TEXT_METRONOME_TITLE, 177, 12, 446, 46, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BEND_TARGET, 24, 344, 369, 61, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_BEND_RECAPTURE, 407, 344, 369, 61, 0, 0, 0},
	PRACTICE_FOOTER,
};

static const GUI_WIDGET_CREATE_INFO metronomeTrainingWidgets[] =
{
	{WINDOW_CreateIndirect, "", ID_WINDOW_METRO_TRAINING, 0, 0, 800, 480, WM_CF_STAYONTOP, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_TRAINING_BACK, 20, 7, 146, 54, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_MODE_FIRST,     24, 111, 242, 52, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_MODE_FIRST + 1, 279, 111, 242, 52, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_MODE_FIRST + 2, 534, 111, 242, 52, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_FIELD_FIRST,      24, 179, 242, 64, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_FIELD_FIRST + 1, 279, 179, 242, 64, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_FIELD_FIRST + 2, 534, 179, 242, 64, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_FIELD_FIRST + 3,  24, 257, 369, 64, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_FIELD_FIRST + 4, 407, 257, 369, 64, 0, 0, 0},
	{BUTTON_CreateIndirect, "", ID_METRO_TRAINING_APPLY,   24, 417, 752, 52, 0, 0, 0},
};

static void MetronomeFormatTime(char *label, unsigned int size, unsigned int seconds)
{
	snprintf(label, size, "%u:%02u", seconds / 60u, seconds % 60u);
}

static uint8_t MetronomeBaseOption(uint8_t picker)
{
	const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
	switch (picker)
	{
	case METRO_PICK_METER: return profile->meter;
	case METRO_PICK_SUBDIVISION: return profile->subdivision;
	case METRO_PICK_SOUND: return profile->sound;
	case METRO_PICK_BURST: return profile->pattern.burst_index;
	case METRO_PICK_REST: return profile->pattern.rest_index;
	case METRO_PICK_EXERCISE: return profile->exercise;
	default: return profile->accent;
	}
}

static int MetronomePanelPicker(int id)
{
	if (id == ID_BUTTON_METRONOME_SOUND)
	{
		if (metronomeMode == PRACTICE_SPEED_BURSTS)
			return METRO_PICK_BURST;
		if (metronomeMode == PRACTICE_EXERCISES)
			return METRO_PICK_EXERCISE;
	}
	if (id == ID_BUTTON_METRONOME_ACCENT && metronomeMode == PRACTICE_SPEED_BURSTS)
		return METRO_PICK_REST;
	return METRO_PICK_METER + id - ID_BUTTON_METRONOME_METER;
}

static void FormatPracticeOption(int picker, unsigned int option, char *value, unsigned int size)
{
	if (picker == METRO_PICK_EXERCISE)
	{
		snprintf(value, size, "%s", practiceExercises[option].name[PracticeSpanish()]);
		return;
	}
	unsigned int number = picker == METRO_PICK_BURST ? metronome_burst_pulses(option) :
		picker == METRO_PICK_REST ? metronome_rest_pulses(option) : option + 1u;
	snprintf(value, size, "%u", number);
}

static void MetronomeFormatTrainingValue(char *value, unsigned int size, uint8_t picker, uint8_t number)
{
	const MetronomeStrings *s = MetronomeText();
	switch (picker)
	{
	case METRO_PICK_INTERVAL:
		snprintf(value, size, "%u %s", (unsigned int)number,
			metronomeDraft.mode == METRONOME_RAMP_MINUTES ? s->minutes[number != 1] : s->bars[number != 1]);
		break;
	case METRO_PICK_STEP:
		snprintf(value, size, "+%u BPM", (unsigned int)number);
		break;
	case METRO_PICK_CAP:
		snprintf(value, size, "%u BPM", number ? (unsigned int)number : (unsigned int)METRONOME_BPM_MAX);
		break;
	case METRO_PICK_DURATION:
		if (number)
			MetronomeFormatTime(value, size, number * 60u);
		else
			snprintf(value, size, "%s", s->unlimited);
		break;
	case METRO_PICK_LEAD:
		if (number)
			snprintf(value, size, "%u %s", (unsigned int)number, s->bars[number != 1]);
		else
			snprintf(value, size, "%s", s->accent[0]);
		break;
	default:
		value[0] = 0;
		break;
	}
}

static void DrawMetronomeCardText(const WIDGET_ITEM_DRAW_INFO *item, const char *label, const char *value,
	GUI_COLOR color, int chevron)
{
	int middle = (item->y0 + item->y1) / 2;
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringAt(label, item->x0 + 17, item->y0 + 8);
	if (chevron)
	{
		uint8_t pen = GUI_SetPenSize(2);
		GUI_DrawLine(item->x1 - 29, middle - 6, item->x1 - 22, middle);
		GUI_DrawLine(item->x1 - 22, middle, item->x1 - 29, middle + 6);
		GUI_SetPenSize(pen);
	}
	GUI_SetFont(GUI_FONT_24B_1);
	GUI_SetColor(color);
	GUI_DispStringAt(value, item->x0 + 17, item->y0 + 27);
}

static int MetronomeOptionId(unsigned int option)
{
	return (metronomePicker == METRO_PICK_EXERCISE ? ID_EXERCISE_OPTION_FIRST : ID_METRO_OPTION_FIRST) + option;
}

static int DrawMetronomeButton(const WIDGET_ITEM_DRAW_INFO *item)
{
	int id = WM_GetId(item->hWin);
	int headingBack = id == ID_PRACTICE_LAB_BACK || id == ID_BUTTON_METRONOME_BACK || id == ID_METRO_TRAINING_BACK;
	int back = headingBack || id == ID_METRO_PICKER_CANCEL;
	int tile = id >= ID_PRACTICE_TILE_FIRST && id < ID_PRACTICE_TILE_FIRST + PRACTICE_TILE_COUNT;
	int unavailable = tile && !PracticeTileAvailable(id - ID_PRACTICE_TILE_FIRST);
	int transport = id == ID_BUTTON_METRONOME_TOGGLE;
	int primary = transport || id == ID_METRO_TRAINING_APPLY || id == ID_METRO_NUMBER_ACCEPT || id == ID_CAL_ACTION;
	int exerciseChoice = id >= ID_EXERCISE_OPTION_FIRST && id < ID_EXERCISE_OPTION_FIRST + (int)GUI_COUNTOF(practiceExercises);
	int choice = exerciseChoice || (id >= ID_METRO_OPTION_FIRST && id < ID_METRO_PICKER_CANCEL);
	int selected = choice ? (id - MetronomeOptionId(0) ==
		(metronomePicker == METRO_PICK_LEAD && hWinMetronomeTraining ? metronomeDraft.lead_in :
		 metronomePicker == METRO_PICK_LEAD ? metronomeProfiles[metronomeMode].training.lead_in :
		 MetronomeBaseOption(metronomePicker))) :
		(id >= ID_METRO_MODE_FIRST && id < ID_METRO_FIELD_FIRST && id - ID_METRO_MODE_FIRST == metronomeDraft.mode);
	int palmChoice = id >= ID_PALM_PATTERN_FIRST && id < ID_PALM_PATTERN_FIRST + (int)GUI_COUNTOF(palmMutePatterns);
	int outline = selected || (palmChoice && id - ID_PALM_PATTERN_FIRST == palmMutePattern) ||
		id == ID_BUTTON_METRONOME_TRAINING || (tile && !unavailable);
	int disabled = unavailable || (id == ID_BEND_RECAPTURE && !metronomeRunning) ||
		(id >= ID_METRO_FIELD_FIRST && id < ID_METRO_FIELD_FIRST + 3 && !metronomeDraft.mode);
	int pressed = BUTTON_IsPressed(item->hWin);
	const MetronomeStrings *strings = MetronomeText();
	int x0 = item->x0, y0 = item->y0, x1 = item->x1, y1 = item->y1;
	int middle = (y0 + y1) / 2;

	if (item->Cmd == WIDGET_ITEM_DRAW_BACKGROUND)
	{
		GUI_COLOR bg = exerciseChoice || (id >= ID_METRO_OPTION_FIRST && id <= ID_METRO_NUMBER_ACCEPT) ?
			SetUserColor(COLOR_PRSET_BKCOLOR) : SetUserColor(COLOR_BK);
		GUI_SetColor(bg);
		GUI_FillRect(x0, y0, x1, y1);
		if (!back || pressed)
		{
			GUI_SetColor(primary ? (pressed ? 0x00a9c747u : METRO_TEAL) :
				(pressed ? (SetUserColor(COLOR_BTN1_PRESSED) & 0x00fefefeu) >> 1 :
					(disabled ? bg : SetUserColor(COLOR_BTN2_UNPRESSED))));
			GUI_FillRoundedRect(x0, y0, x1, y1, 10);
			if (!primary)
			{
				uint8_t pen = GUI_SetPenSize(outline ? 2 : 1);
				GUI_SetColor(outline ? METRO_TEAL : SetUserColor(COLOR_BTN2_LINE));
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
	if (tile)
	{
		GUI_RECT title = {x0 + 8, y0 + 23, x1 - 8, y0 + 62};
		GUI_RECT status = {x0 + 8, y0 + 63, x1 - 8, y1 - 22};
		GUI_SetFont(GUI_FONT_20B_1);
		GUI_DispStringInRect(strings->tiles[id - ID_PRACTICE_TILE_FIRST], &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
		GUI_SetFont(GUI_FONT_16_1);
		GUI_SetColor(unavailable ? METRO_MUTED : METRO_TEAL);
		GUI_DispStringInRect(strings->availability[unavailable], &status, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
	else if (id >= ID_BUTTON_METRONOME_METER && id <= ID_BUTTON_METRONOME_ACCENT)
	{
		const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
		const char *values[] = {metronomeMeters[profile->meter], strings->notes[profile->subdivision],
			strings->sounds[profile->sound], strings->accent[profile->accent]};
		int picker = MetronomePanelPicker(id);
		if (picker >= METRO_PICK_BURST)
		{
			char value[32];
			FormatPracticeOption(picker, MetronomeBaseOption(picker), value, sizeof(value));
			DrawMetronomeCardText(item, strings->practiceLabels[picker - METRO_PICK_BURST], value,
				SetUserColor(COLOR_TEXT_LIGHT), 1);
		}
		else
		{
			int option = picker - METRO_PICK_METER;
			DrawMetronomeCardText(item, strings->labels[option], values[option],
				picker == METRO_PICK_ACCENT && profile->accent ? METRO_AMBER : SetUserColor(COLOR_TEXT_LIGHT), 1);
		}
	}
	else if (id >= ID_METRO_FIELD_FIRST && id < ID_METRO_TRAINING_APPLY)
	{
		const uint8_t values[] = {metronomeDraft.interval, metronomeDraft.step, metronomeDraft.max_bpm,
			metronomeDraft.duration_minutes, metronomeDraft.lead_in};
		int field = id - ID_METRO_FIELD_FIRST;
		char value[32] = "-";
		if (!disabled)
			MetronomeFormatTrainingValue(value, sizeof(value), METRO_PICK_INTERVAL + field, values[field]);
		DrawMetronomeCardText(item, strings->fields[field], value,
			disabled ? METRO_MUTED : SetUserColor(COLOR_TEXT_LIGHT), !disabled);
	}
	else
	{
		GUI_RECT rect = {x0, y0, x1, y1};
		if (transport)
		{
			const char *label = strings->transport[metronomeRunning];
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
			char label[48];
			BUTTON_GetText(item->hWin, label, sizeof(label));
			GUI_SetColor(primary ? METRO_INK : outline ? METRO_TEAL :
				(id == ID_BEND_RECAPTURE && disabled ? METRO_MUTED : SetUserColor(COLOR_TEXT_LIGHT)));
			GUI_SetFont(headingBack ? &GUI_Fontmp100ENCNRegular34 :
				((choice && !exerciseChoice) || palmChoice || primary ? GUI_FONT_24B_1 : GUI_FONT_20B_1));
			if (choice)
			{
				rect.x0 += 22;
				if (selected)
				{
					rect.x1 = x1 - 44;
					uint8_t pen = GUI_SetPenSize(2);
					GUI_DrawLine(x1 - 40, middle, x1 - 35, middle + 5);
					GUI_DrawLine(x1 - 35, middle + 5, x1 - 26, middle - 6);
					GUI_SetPenSize(pen);
				}
			}
			GUI_DispStringInRect(label, &rect, (choice ? GUI_TA_LEFT : GUI_TA_HCENTER) | GUI_TA_VCENTER);
		}
	}
	return 0;
}

static void DrawPracticeMetrics(void)
{
	const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
	const MetronomeStrings *s = MetronomeText();
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(METRO_MUTED);
	if (metronomeMode == PRACTICE_SPEED_BURSTS)
	{
		const unsigned int pulses_per_minute = profile->bpm * (profile->subdivision + 1u);
		const unsigned int rate10 = (pulses_per_minute + 3u) / 6u;
		const unsigned int length = (60000u * metronome_burst_pulses(profile->pattern.burst_index) +
			pulses_per_minute / 2u) / pulses_per_minute;
		GUI_RECT left = {9, 14, 163, 42}, right = {589, 14, 742, 42};
		char value[32];
		snprintf(value, sizeof(value), s->rate, rate10 / 10u, rate10 % 10u);
		GUI_DispStringInRect(value, &left, GUI_TA_HCENTER | GUI_TA_VCENTER);
		snprintf(value, sizeof(value), s->burstLength, length);
		GUI_DispStringInRect(value, &right, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
	else if (metronomeMode == PRACTICE_SILENT_CLICK)
	{
		GUI_RECT info = {36, 80, 331, METRO_DOTS_H - 3};
		GUI_DispStringInRect(s->silentSummary, &info, GUI_TA_LEFT | GUI_TA_VCENTER);
	}
}

static void DrawMetronomeMonitorCard(int width)
{
	GUI_SetBkColor(SetUserColor(COLOR_BK));
	GUI_Clear();
	GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
	GUI_FillRoundedRect(0, 0, width - 1, METRO_DOTS_H - 1, 14);
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawRoundedRect(0, 0, width - 1, METRO_DOTS_H - 1, 14);
	GUI_SetTextMode(GUI_TM_TRANS);
}

static void MetronomeDotsCallback(WM_MESSAGE *message)
{
	if (message->MsgId != WM_PAINT)
	{
		WM_DefaultProc(message);
		return;
	}

	const int width = MetronomeDotsWidth();
	const int center = width / 2;
	const int spacing = width == METRO_SPLIT_W && metronomeDotBeats == 6 ? 31 : 34;
	const int valid = metronomeLive.position != METRONOME_POSITION_INVALID;
	const int beat = valid ? metronomeLive.position / metronomeDotSubdivisions : -1;
	const int sub = valid ? metronomeLive.position % metronomeDotSubdivisions : -1;
	GUI_RECT caption = {metronomeMode == PRACTICE_SILENT_CLICK ? 331 : 0, 80, width - 1, METRO_DOTS_H - 3};
	char position[112];
	uint8_t pen = GUI_SetPenSize(1);

	DrawMetronomeMonitorCard(width);
	GUI_SetFont(GUI_FONT_16B_ASCII);
	for (int i = 0; i < metronomeDotBeats; ++i)
	{
		int x = center + (2 * i + 1 - metronomeDotBeats) * spacing;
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
		GUI_SetColor(sub == i ? (metronomeLive.position == 0 && metronomeDotAccent ? METRO_AMBER : METRO_TEAL) : METRO_MUTED);
		if (sub == i)
			GUI_FillCircle(x, 67, 5);
		else
			GUI_DrawCircle(x, 67, 4);
	}

	const MetronomeStrings *strings = MetronomeText();
	const char *status = strings->status[metronomeLive.state];
	GUI_COLOR color = METRO_MUTED;
	if (metronomeLinkError)
	{
		status = strings->linkError;
		color = METRO_AMBER;
	}
	else if (metronomeLive.state == METRONOME_LEAD_IN)
	{
		snprintf(position, sizeof(position), PracticeHasCountIn() ?
			(PracticeSpanish() ? "Cuenta previa: %u/%u" : "Count-in: %u/%u") : strings->leadStatus,
			(unsigned int)metronomeLive.lead_in_bar, (unsigned int)metronomeSent.training.lead_in);
		status = position;
		color = METRO_AMBER;
	}
	else if (metronomeLive.state == METRONOME_PRACTICE && metronome_has_training(&metronomeSent.training))
	{
		status = strings->untimedStatus;
		if (metronomeSent.training.duration_minutes)
		{
			char time[8];
			MetronomeFormatTime(time, sizeof(time), metronomeLive.remaining_seconds);
			snprintf(position, sizeof(position), strings->timedStatus, time);
			status = position;
		}
		color = METRO_TEAL;
	}
	else if (metronomeLive.cycle_step)
	{
		const MetronomePattern *pattern = &metronomeSent.pattern;
		const unsigned int step = metronomeLive.cycle_step;
		const int audible = metronome_pattern_audible(pattern, step);
		const int bursts = pattern->mode == METRONOME_PATTERN_BURSTS;
		const unsigned int on = bursts ? metronome_burst_pulses(pattern->burst_index) : METRONOME_AUDIBLE_BARS;
		const unsigned int off = bursts ? metronome_rest_pulses(pattern->rest_index) : METRONOME_AUDIBLE_BARS;
		snprintf(position, sizeof(position), "%s · %u/%u", strings->phases[(bursts ? 0 : 2) + !audible],
			audible ? step : step - on, audible ? on : off);
		status = position;
		color = audible ? METRO_TEAL : METRO_AMBER;
	}
	else if (valid)
	{
		snprintf(position, sizeof(position), strings->position, (unsigned int)(beat + 1),
			(unsigned int)metronomeDotBeats, (unsigned int)(sub + 1), (unsigned int)metronomeDotSubdivisions);
		status = position;
	}
	else if (metronomeLive.state == METRONOME_COMPLETE || metronomeLive.state == METRONOME_EXPIRED)
		color = metronomeLive.state == METRONOME_COMPLETE ? METRO_TEAL : METRO_AMBER;
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(color);
	GUI_DispStringInRect(status, &caption, GUI_TA_HCENTER | GUI_TA_VCENTER);
	DrawPracticeMetrics();
	GUI_SetPenSize(pen);
}

static void PalmMuteMonitorCallback(WM_MESSAGE *message)
{
	if (message->MsgId != WM_PAINT)
	{
		WM_DefaultProc(message);
		return;
	}

	const MetronomeStrings *s = MetronomeText();
	const int valid = !metronomeLinkError && metronomeLive.position != METRONOME_POSITION_INVALID;
	const char *status = s->status[metronomeLive.state];
	GUI_COLOR statusColor = METRO_MUTED;
	char label[112];
	if (metronomeLinkError)
	{
		status = s->linkError;
		statusColor = METRO_AMBER;
	}
	else if (metronomeLive.state == METRONOME_LEAD_IN)
	{
		snprintf(label, sizeof(label), PracticeSpanish() ? "Cuenta previa: %u/%u" : "Count-in: %u/%u",
			(unsigned int)metronomeLive.lead_in_bar, (unsigned int)metronomeSent.training.lead_in);
		status = label;
		statusColor = METRO_AMBER;
	}
	else if (palmMuteStep != METRONOME_POSITION_INVALID)
	{
		const int spanish = PracticeSpanish();
		const char *const classes[] = {spanish ? "Sin ataques" : "No attack yet",
			spanish ? "Sin clasificar" : "Unclassified", spanish ? "Último: apagada" : "Latest: Muted",
			spanish ? "Último: sin apagar" : "Latest: Open"};
		status = palmOpenMin ? classes[metronomeLive.palm] : (spanish ? "Calibra para identificar" : "Calibrate to classify");
		if (metronomeLive.palm >= METRONOME_PALM_MUTED)
			statusColor = METRO_TEAL;
	}

	GUI_RECT setup = {16, 3, 360, 31}, position = {361, 3, 735, 31};
	GUI_RECT legend = {16, 79, 360, 105}, state = {361, 79, 735, 105};
	DrawMetronomeMonitorCard(METRO_DOTS_W);
	GUI_SetFont(GUI_FONT_20_1);
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	GUI_DispStringInRect(s->palmSetup, &setup, GUI_TA_LEFT | GUI_TA_VCENTER);
	if (valid)
	{
		char beat[80];
		snprintf(beat, sizeof(beat), s->position, metronomeLive.position / (unsigned int)metronomeDotSubdivisions + 1u,
			(unsigned int)metronomeDotBeats, metronomeLive.position % (unsigned int)metronomeDotSubdivisions + 1u,
			(unsigned int)metronomeDotSubdivisions);
		GUI_SetFont(GUI_FONT_16_1);
		GUI_SetColor(metronomeLive.position == 0 && metronomeDotAccent ? METRO_AMBER : METRO_MUTED);
		GUI_DispStringInRect(beat, &position, GUI_TA_RIGHT | GUI_TA_VCENTER);
	}
	GUI_SetFont(GUI_FONT_32B_1);
	for (unsigned int i = 0; i < METRONOME_PALM_STEPS; ++i)
	{
		const int x = 181 + 100 * i;
		GUI_RECT cell = {x, 34, x + 89, 77};
		char symbol[] = {palmMutePatterns[palmMutePattern][i], 0};
		GUI_SetColor(i == palmMuteStep ? METRO_TEAL : SetUserColor(COLOR_BTN2_UNPRESSED));
		GUI_FillRoundedRect(cell.x0, cell.y0, cell.x1, cell.y1, 8);
		GUI_SetColor(i == palmMuteStep ? METRO_INK : SetUserColor(COLOR_TEXT_LIGHT));
		GUI_DispStringInRect(symbol, &cell, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect(s->palmLegend, &legend, GUI_TA_LEFT | GUI_TA_VCENTER);
	GUI_SetColor(statusColor);
	GUI_DispStringInRect(status, &state, GUI_TA_RIGHT | GUI_TA_VCENTER);
}

static int DynamicsShowWaiting(const MetronomeTelemetry *data, uint8_t linkError)
{
	return !linkError && data->state == METRONOME_PRACTICE && !data->analysis.count;
}

static void DrawPickingAnalysis(const MetronomeStrings *s, const MetronomeAnalysisTelemetry *attack)
{
	const unsigned int counts[] = {attack->hits, attack->missed, attack->extra};
	GUI_RECT title = {0, 6, METRO_SPLIT_W - 1, 26};
	GUI_RECT timing = {0, 27, METRO_SPLIT_W - 1, 55};
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect(s->latestAttack, &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_SetFont(GUI_FONT_24B_1);
	GUI_SetColor(attack->timing == METRONOME_ATTACK_ON_TIME ? METRO_TEAL :
		attack->timing == METRONOME_ATTACK_NONE ? METRO_MUTED : METRO_AMBER);
	GUI_DispStringInRect(s->attackTiming[attack->timing], &timing, GUI_TA_HCENTER | GUI_TA_VCENTER);
	for (unsigned int i = 0; i < GUI_COUNTOF(counts); ++i)
	{
		GUI_RECT label = {10 + 116 * i, 57, 126 + 116 * i, 77};
		GUI_RECT count = {label.x0, 77, label.x1, 105};
		char value[6]; /* uint16_t, plus terminator. */
		snprintf(value, sizeof(value), "%u", counts[i]);
		GUI_SetFont(GUI_FONT_16_1);
		GUI_SetColor(METRO_MUTED);
		GUI_DispStringInRect(s->timingCounts[i], &label, GUI_TA_HCENTER | GUI_TA_VCENTER);
		GUI_SetFont(GUI_FONT_20B_1);
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
		GUI_DispStringInRect(value, &count, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
}

static void DrawDynamicsAnalysis(const MetronomeStrings *s, const MetronomeTelemetry *data, uint8_t linkError)
{
	const MetronomeAnalysisTelemetry *attack = &data->analysis;
	const int top = 33, bottom = 79;
	GUI_RECT title = {0, 6, METRO_SPLIT_W - 1, 26};
	GUI_RECT max = {5, 28, 37, 46}, min = {5, 66, 37, 84};
	GUI_SetFont(GUI_FONT_16_1);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect(s->attackIntensity, &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_DispStringInRect("127", &max, GUI_TA_RIGHT | GUI_TA_VCENTER);
	GUI_DispStringInRect("0", &min, GUI_TA_RIGHT | GUI_TA_VCENTER);
	for (unsigned int i = 0; i < METRONOME_ATTACK_HISTORY; ++i)
	{
		int x = 43 + 39 * i;
		GUI_SetColor(METRO_DOT_FRAME);
		GUI_DrawRect(x, top, x + 32, bottom);
		if (i < attack->count)
		{
			/* Oldest first, mapping amplitudes 1..127 to 1..45 pixels. */
			int height = 1 + (attack->levels[i] - 1) * (bottom - top - 2) / (METRONOME_ATTACK_LEVEL_MAX - 1);
			GUI_SetColor(METRO_TEAL);
			GUI_FillRect(x + 2, bottom - height, x + 30, bottom - 1);
		}
	}
	if (DynamicsShowWaiting(data, linkError))
	{
		GUI_RECT status = {0, 83, METRO_SPLIT_W - 1, 106};
		GUI_SetColor(METRO_MUTED);
		GUI_DispStringInRect(s->attackWaiting[data->analysis.signal != 0], &status, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
}

static void MetronomeAnalysisCallback(WM_MESSAGE *message)
{
	if (message->MsgId != WM_PAINT)
	{
		WM_DefaultProc(message);
		return;
	}

	const MetronomeStrings *s = MetronomeText();
	uint8_t pen = GUI_SetPenSize(1);
	DrawMetronomeMonitorCard(METRO_SPLIT_W);
	if (!metronomeLinkError && metronomeLive.state == METRONOME_LEAD_IN)
	{
		GUI_RECT rect = {9, 6, METRO_SPLIT_W - 10, METRO_DOTS_H - 7};
		GUI_SetFont(GUI_FONT_20_1);
		GUI_SetColor(METRO_MUTED);
		GUI_DispStringInRect(PracticeSpanish() ? "Toca después de la cuenta" : "Play after the count-in",
			&rect, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
	else if (metronomeProfiles[metronomeMode].analysis == METRONOME_ANALYSIS_PICKING)
		DrawPickingAnalysis(s, &metronomeLive.analysis);
	else
		DrawDynamicsAnalysis(s, &metronomeLive, metronomeLinkError);
	GUI_SetPenSize(pen);
}

static int MetronomeAnalysisChanged(const MetronomeTelemetry *data, uint8_t linkError)
{
	if (metronomeMode == PRACTICE_BEND_TRAINER)
		return data->bend.status != metronomeLive.bend.status || data->bend.cents != metronomeLive.bend.cents ||
			data->bend.base_decihz != metronomeLive.bend.base_decihz || data->state != metronomeLive.state ||
			linkError != metronomeLinkError;
	if (data->state != metronomeLive.state || linkError != metronomeLinkError)
		return 1;
	const MetronomeAnalysisTelemetry *a = &data->analysis, *b = &metronomeLive.analysis;
	if (metronomeProfiles[metronomeMode].analysis == METRONOME_ANALYSIS_PICKING)
		return a->timing != b->timing || a->hits != b->hits || a->missed != b->missed || a->extra != b->extra;

	int waiting = DynamicsShowWaiting(data, linkError);
	if (a->count != b->count || waiting != DynamicsShowWaiting(&metronomeLive, metronomeLinkError) ||
		(waiting && a->signal != b->signal))
		return 1;
	for (int i = 0; i < a->count; ++i)
		if (a->levels[i] != b->levels[i])
			return 1;
	return 0;
}

static void UpdateMetronomeLive(const MetronomeTelemetry *data, uint8_t linkError)
{
	const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
	uint8_t beats = metronome_beats(profile->meter);
	uint8_t subdivisions = profile->subdivision + 1u;
	uint8_t palmStep = metronomeMode == PRACTICE_PALM_MUTE && !linkError ?
		metronome_palm_step(&metronomeSent, data) : METRONOME_POSITION_INVALID;
	int invalidate = data->position != metronomeLive.position || data->cycle_step != metronomeLive.cycle_step ||
		data->palm != metronomeLive.palm || palmStep != palmMuteStep ||
		beats != metronomeDotBeats ||
		subdivisions != metronomeDotSubdivisions || profile->accent != metronomeDotAccent ||
		linkError != metronomeLinkError || data->state != metronomeLive.state ||
		data->lead_in_bar != metronomeLive.lead_in_bar || data->remaining_seconds != metronomeLive.remaining_seconds;
	metronomePanelDirty |= data->remaining_seconds != metronomeLive.remaining_seconds ||
		data->take.frames / METRONOME_SAMPLE_RATE != metronomeLive.take.frames / METRONOME_SAMPLE_RATE;
	int invalidateAnalysis = hWinMetronomeAnalysis && MetronomeAnalysisChanged(data, linkError);
	metronomePanelDirty |= data->bpm != metronomeLive.bpm || data->state != metronomeLive.state;
	metronomeLive = *data;
	metronomeLinkError = linkError;
	metronomeDotBeats = beats;
	metronomeDotSubdivisions = subdivisions;
	metronomeDotAccent = profile->accent;
	palmMuteStep = palmStep;
	if (invalidate && hWinMetronomeDots)
		WM_InvalidateWindow(hWinMetronomeDots);
	if (invalidateAnalysis)
		WM_InvalidateWindow(hWinMetronomeAnalysis);
}

static void DrawMetronomeFrame(void)
{
	GUI_SetBkColor(SetUserColor(COLOR_BK));
	GUI_Clear();
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawHLine(68, 0, 799);
	GUI_SetTextMode(GUI_TM_TRANS);
}

static void LocalizePracticeLab(WM_HWIN window)
{
	BUTTON_SetText(WM_GetDialogItem(window, ID_PRACTICE_LAB_BACK), MetronomeText()->back);
	for (int tile = 0; tile < PRACTICE_TILE_COUNT; ++tile)
		WM_InvalidateWindow(WM_GetDialogItem(window, ID_PRACTICE_TILE_FIRST + tile));
	WM_InvalidateWindow(window);
}

static void PracticeLabCallback(WM_MESSAGE *message)
{
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_PRACTICE_LAB_BACK), DrawMetronomeButton);
		for (int tile = 0; tile < PRACTICE_TILE_COUNT; ++tile)
		{
			WM_HWIN item = WM_GetDialogItem(message->hWin, ID_PRACTICE_TILE_FIRST + tile);
			BUTTON_SetSkin(item, DrawMetronomeButton);
			if (!PracticeTileAvailable(tile))
				WM_DisableWindow(item);
		}
		LocalizePracticeLab(message->hWin);
		break;
	case WM_PAINT:
	{
		GUI_RECT title = {185, 7, 615, 61};
		DrawMetronomeFrame();
		GUI_SetFont(&GUI_Fontmp100ENCNRegular34);
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
		GUI_DispStringInRect(MetronomeText()->labTitle, &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
		break;
	}
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED && practiceLabRequested &&
			!hWinMetronomePanel && !metronomePanelRequested)
		{
			int id = WM_GetId(message->hWinSrc);
			if (id == ID_PRACTICE_LAB_BACK)
				practiceLabRequested = 0;
			else if (PracticeTileAvailable(id - ID_PRACTICE_TILE_FIRST))
			{
				metronomeMode = id - ID_PRACTICE_TILE_FIRST;
				metronomePanelRequested = 1;
			}
		}
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

typedef struct
{
	const char *time, *bars, *empty, *partial, *question, *reset, *confirm;
} PracticeStatsStrings;

static const PracticeStatsStrings *PracticeStatsText(void)
{
	static const PracticeStatsStrings en = {"Active time", "Complete bars", "No confirmed result",
		"Confirmed time and bars only. A take ended without confirmation.",
		"Clear statistics? Mode settings will be kept.", "Reset", "Confirm reset"};
	static const PracticeStatsStrings es = {"Tiempo activo", "Compases completos", "Sin resultado confirmado",
		"Solo tiempo y compases confirmados. Una toma quedó sin confirmar.",
		"¿Borrar las estadísticas? Se conservarán los ajustes.", "Reiniciar", "Confirmar reinicio"};
	return PracticeSpanish() ? &es : &en;
}

static void LocalizePracticeStatistics(WM_HWIN window)
{
	const PracticeStatsStrings *s = PracticeStatsText();
	WM_HWIN cancel = WM_GetDialogItem(window, ID_STATS_CANCEL);
	BUTTON_SetText(WM_GetDialogItem(window, ID_BUTTON_METRONOME_BACK), MetronomeText()->back);
	BUTTON_SetText(WM_GetDialogItem(window, ID_STATS_RESET), practiceResetConfirm ? s->confirm : s->reset);
	BUTTON_SetText(cancel, MetronomeText()->cancel);
	WM_HWIN reset = WM_GetDialogItem(window, ID_STATS_RESET);
	if (metronomeRunning)
		WM_HideWindow(reset);
	else
		WM_ShowWindow(reset);
	if (practiceResetConfirm)
		WM_ShowWindow(cancel);
	else
		WM_HideWindow(cancel);
	WM_InvalidateWindow(window);
}

/* The target uses newlib-nano, which does not format long long with printf. */
static const char *PracticeStatsDecimal(char text[21], uint64_t value)
{
	unsigned int i = 20;
	text[i] = '\0';
	do {
		text[--i] = (char)('0' + value % 10u);
		value /= 10u;
	} while (value);
	return text + i;
}

static void DrawPracticeStatsRow(int y, int height, const char *label, const char *value)
{
	GUI_RECT name = {44, y, 745, y + 26};
	GUI_RECT result = {44, y + 26, 756, y + height - 4};
	GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
	GUI_FillRoundedRect(24, y, 775, y + height, 12);
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	GUI_SetFont(GUI_FONT_20B_1);
	GUI_DispStringInRect(label, &name, GUI_TA_LEFT | GUI_TA_VCENTER);
	GUI_SetFont(GUI_FONT_20_1);
	GUI_DispStringInRect(value, &result, GUI_TA_LEFT | GUI_TA_VCENTER);
}

static void DrawPracticeStatistics(void)
{
	const MetronomeStrings *m = MetronomeText();
	const PracticeStatsStrings *s = PracticeStatsText();
	const PracticeSummary *summary = &practiceStatistics[metronomeMode].summary;
	const uint64_t seconds = summary->frames / METRONOME_SAMPLE_RATE;
	const unsigned int ms = (unsigned int)(summary->frames % METRONOME_SAMPLE_RATE) * 1000u / METRONOME_SAMPLE_RATE;
	GUI_RECT title = {185, 7, 615, 61};
	GUI_RECT notice = {24, 364, 776, 409};
	char number[21], value[128], label[80];
	DrawMetronomeFrame();
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	GUI_SetFont(&GUI_Fontmp100ENCNRegular34);
	GUI_DispStringInRect(m->tiles[metronomeMode], &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
	const int hasBars = metronomeMode != PRACTICE_BEND_TRAINER;
	snprintf(label, sizeof(label), "%s%s%s", s->time, hasBars ? " / " : "", hasBars ? s->bars : "");
	snprintf(value, sizeof(value), "%s:%02u:%02u.%03u", PracticeStatsDecimal(number, seconds / 3600u),
		(unsigned int)(seconds / 60u % 60u), (unsigned int)(seconds % 60u), ms);
	if (hasBars)
	{
		size_t len = strlen(value);
		snprintf(value + len, sizeof(value) - len, "  /  %s", PracticeStatsDecimal(number, summary->bars));
	}
	DrawPracticeStatsRow(84, 80, label, value);
	if (summary->picking_valid)
		snprintf(value, sizeof(value), "%s: %u   |   %s: %u   |   %s: %u",
			m->timingCounts[0], (unsigned int)summary->hits, m->timingCounts[1], (unsigned int)summary->missed,
			m->timingCounts[2], (unsigned int)summary->extra);
	if (metronomeMode == PRACTICE_PICKING_COACH)
		DrawPracticeStatsRow(176, 80, m->tiles[PRACTICE_PICKING_COACH], summary->picking_valid ? value : s->empty);
	if (summary->bend_target)
		snprintf(value, sizeof(value), "%s: +%u cents   |   %+d cents   |   %s", m->bendTarget,
			(unsigned int)summary->bend_target, (int)summary->bend_cents,
			m->bendResult[1 + metronome_bend_result(summary->bend_cents, summary->bend_target)]);
	if (metronomeMode == PRACTICE_BEND_TRAINER)
		DrawPracticeStatsRow(176, 80,
			m->tiles[PRACTICE_BEND_TRAINER], summary->bend_target ? value : s->empty);
	if (practiceResetConfirm || summary->partial)
	{
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
		GUI_SetFont(GUI_FONT_20_1);
		GUI_DispStringInRect(practiceResetConfirm ? s->question : s->partial, &notice, GUI_TA_HCENTER | GUI_TA_VCENTER);
	}
}

static void PracticeStatisticsCallback(WM_MESSAGE *message)
{
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
		practiceResetConfirm = 0;
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_BACK), DrawMetronomeButton);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_STATS_RESET), DrawMetronomeButton);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_STATS_CANCEL), DrawMetronomeButton);
		LocalizePracticeStatistics(message->hWin);
		break;
	case WM_PAINT:
		DrawPracticeStatistics();
		break;
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED && metronomePanelRequested)
		{
			int id = WM_GetId(message->hWinSrc);
			if (id == ID_BUTTON_METRONOME_BACK)
				practiceDetailsRequested = 0;
			else if (!metronomeRunning && (id == ID_STATS_CANCEL || id == ID_STATS_RESET))
			{
				if (id == ID_STATS_RESET && practiceResetConfirm)
					practice_stats_reset(&practiceStatistics[metronomeMode]);
				practiceResetConfirm = id == ID_STATS_RESET && !practiceResetConfirm;
				LocalizePracticeStatistics(message->hWin);
			}
		}
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

static void PracticeInfoCallback(WM_MESSAGE *message)
{
	static const char *const en[PRACTICE_TILE_COUNT] = {
		"Keep a steady beat at a tempo and subdivision of your choice.",
		"Build speed by increasing the tempo in controlled steps.",
		"Alternate fast bursts and rests to practise speed without staying tense.",
		"Play one pick attack per pulse. Use Calibrate to measure a timing offset for scoring.",
		"On the open sixth string, use the edge of your picking hand near the bridge for X, lift it for O, and skip the attack on a dot. "
		"Use Calibrate to identify the latest clear attack.",
		"Use alternating downstrokes and upstrokes, one note per pulse in the tab.",
		"Keep the beat during silent bars and check it when the click returns.",
		"Bend one note toward the chosen pitch interval.",
		"Compare the strength of your attacks to practise an even touch."
	};
	static const char *const es[PRACTICE_TILE_COUNT] = {
		"Mantén un pulso constante al tempo y subdivisión que elijas.",
		"Gana velocidad aumentando el tempo en pasos controlados.",
		"Alterna ráfagas rápidas y descansos para practicar velocidad sin tensión.",
		"Toca un ataque de púa por pulso. Usa Calibrar para medir el desfase de la puntuación.",
		"En la sexta cuerda al aire, apoya el canto de la mano de la púa junto al puente para X, levántala para O y no ataques en el punto. "
		"Usa Calibrar para identificar el último ataque claro.",
		"Sigue la tablatura alternando púa abajo y arriba, una nota por pulso.",
		"Mantén el pulso en los compases mudos y compruébalo cuando vuelva el clic.",
		"Estira la cuerda hasta alcanzar el intervalo elegido.",
		"Compara la fuerza de tus ataques para practicar un toque uniforme."
	};
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
	{
		WM_HWIN back = WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_BACK);
		BUTTON_SetSkin(back, DrawMetronomeButton);
		BUTTON_SetText(back, MetronomeText()->back);
		break;
	}
	case WM_PAINT:
	{
		GUI_RECT title = {185, 7, 615, 61};
		const char *sentence = (PracticeSpanish() ? es : en)[metronomeMode];
		DrawMetronomeFrame();
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
		GUI_SetFont(&GUI_Fontmp100ENCNRegular34);
		GUI_DispStringInRect(MetronomeText()->tiles[metronomeMode], &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
		GUI_SetFont(GUI_FONT_20_1);
		GUI_DispStringInRectWrap(sentence, &(GUI_RECT){50, 105, 749, 379},
			GUI_TA_HCENTER | GUI_TA_VCENTER, GUI_WRAPMODE_WORD);
		break;
	}
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED && WM_GetId(message->hWinSrc) == ID_BUTTON_METRONOME_BACK)
			practiceDetailsRequested = 0;
		break;
	default: WM_DefaultProc(message); break;
	}
}

static void ServicePracticeDetails(void)
{
	if (!practiceDetailsRequested && hWinPracticeDetails)
	{
		GUI_EndDialog(hWinPracticeDetails, 0);
		hWinPracticeDetails = 0;
	}
	else if (practiceDetailsRequested && !hWinPracticeDetails)
	{
		if (practiceDetailsRequested == 1)
			hWinPracticeDetails = GUI_CreateDialogBox(practiceInfoWidgets, GUI_COUNTOF(practiceInfoWidgets),
				PracticeInfoCallback, hWinMetronomePanel, 0, 0);
		else
			hWinPracticeDetails = GUI_CreateDialogBox(practiceStatisticsWidgets, GUI_COUNTOF(practiceStatisticsWidgets),
				PracticeStatisticsCallback, hWinMetronomePanel, 0, 0);
		if (!hWinPracticeDetails)
			practiceDetailsRequested = 0;
	}
}

static void DrawMetronomeHeader(void)
{
	GUI_RECT bpmLabel = {436, 100, 510, 142};
	DrawMetronomeFrame();
	GUI_SetFont(GUI_FONT_20_ASCII);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect("BPM", &bpmLabel, GUI_TA_LEFT | GUI_TA_VCENTER);
}

static const GUI_RECT practiceTabRect = {407, 158, 775, 404};

static void DrawPracticeTab(void)
{
	const GUI_RECT *r = &practiceTabRect;
	const char *const *tab = practiceExercises[metronomeProfiles[PRACTICE_EXERCISES].exercise].tab;
	GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
	GUI_FillRoundedRect(r->x0, r->y0, r->x1, r->y1, 14);
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawRoundedRect(r->x0, r->y0, r->x1, r->y1, 14);
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	GUI_SetFont(GUI_FONT_8X16X2X2);
	for (int row = 0; row < 6; ++row)
		GUI_DispStringAt(tab[row], r->x0 + 32, r->y0 + 22 + 34 * row);
}

static void InitPracticeFooter(WM_HWIN window)
{
	for (int id = ID_PRACTICE_TIMER; id <= ID_PRACTICE_INFO; ++id)
		BUTTON_SetSkin(WM_GetDialogItem(window, id), DrawMetronomeButton);
}

static void RefreshPracticeFooter(WM_HWIN window)
{
	const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
	const int spanish = PracticeSpanish();
	char label[48], time[24];
	const unsigned int minutes = profile->training.duration_minutes;
	if (metronomeRunning && metronomeLive.take.state == METRONOME_TAKE_ACTIVE)
	{
		const uint8_t timed = metronomeSent.training.duration_minutes != 0;
		const uint64_t elapsed = metronomeLive.take.frames / METRONOME_SAMPLE_RATE;
		const unsigned int seconds = timed ? metronomeLive.remaining_seconds :
			(elapsed > 359999u ? 359999u : (unsigned int)elapsed);
		MetronomeFormatTime(time, sizeof(time), seconds);
		snprintf(label, sizeof(label), "%s %s", timed ? (spanish ? "Restan" : "Left") :
			(spanish ? "Activo" : "Elapsed"), time);
	}
	else if (minutes && metronomeLive.state == METRONOME_COMPLETE)
		snprintf(label, sizeof(label), "%s 00:00", spanish ? "Restan" : "Left");
	else if (minutes)
		snprintf(label, sizeof(label), "%s: %u min", spanish ? "Tiempo" : "Timer", minutes);
	else
		snprintf(label, sizeof(label), "%s", spanish ? "Tiempo: libre" : "Timer: off");
	BUTTON_SetText(WM_GetDialogItem(window, ID_PRACTICE_TIMER), label);
	snprintf(label, sizeof(label), "%s: %s", spanish ? "Volumen" : "Volume",
		(const char *const[]){"0 dB", "+6 dB", "+12 dB", "+18 dB", "+24 dB"}[profile->volume]);
	BUTTON_SetText(WM_GetDialogItem(window, ID_PRACTICE_VOLUME), label);
	BUTTON_SetText(WM_GetDialogItem(window, ID_PRACTICE_STATS), MetronomeText()->statistics);
	BUTTON_SetText(WM_GetDialogItem(window, ID_PRACTICE_INFO), "Info");
}

static int PracticeFooterAction(int id)
{
	switch (id)
	{
	case ID_PRACTICE_TIMER: metronomePickerRequested = METRO_PICK_DURATION; break;
	case ID_PRACTICE_STATS: practiceDetailsRequested = 2; break;
	case ID_PRACTICE_INFO: practiceDetailsRequested = 1; break;
	case ID_PRACTICE_VOLUME:
	{
		MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
		profile->volume = (profile->volume + 1u) % METRONOME_VOLUME_COUNT;
		metronomePanelDirty = 1;
		break;
	}
	default: return 0;
	}
	return 1;
}

static void LocalizeMetronomePanel(WM_HWIN window)
{
	const MetronomeStrings *s = MetronomeText();
	BUTTON_SetText(WM_GetDialogItem(window, ID_BUTTON_METRONOME_BACK), s->back);
	TEXT_SetText(WM_GetDialogItem(window, ID_TEXT_METRONOME_TITLE), s->tiles[metronomeMode]);
	if (metronomeMode == PRACTICE_BEND_TRAINER)
	{
		BUTTON_SetText(WM_GetDialogItem(window, ID_BEND_RECAPTURE), s->bendRecapture);
		WM_InvalidateWindow(WM_GetDialogItem(window, ID_BUTTON_METRONOME_TOGGLE));
	}
	else if (!PracticeHasCountIn())
		BUTTON_SetText(WM_GetDialogItem(window, ID_BUTTON_METRONOME_TRAINING), s->training);
	if (PracticeHasCalibration())
		BUTTON_SetText(WM_GetDialogItem(window, ID_PRACTICE_CALIBRATE), PracticeSpanish() ? "Calibrar" : "Calibrate");
	metronomePanelDirty = 1;
}

static void RefreshMetronomePanel(WM_HWIN window)
{
	RefreshPracticeFooter(window);
	if (PracticeHasCountIn())
	{
		char countIn[40];
		snprintf(countIn, sizeof(countIn), "%s: %u", PracticeSpanish() ? "Cuenta" : "Count-in",
			(unsigned int)metronomeProfiles[metronomeMode].training.lead_in);
		BUTTON_SetText(WM_GetDialogItem(window, ID_BUTTON_METRONOME_TRAINING), countIn);
	}
	if (metronomeMode == PRACTICE_BEND_TRAINER)
	{
		char label[48];
		snprintf(label, sizeof(label), "%s: +%u cents", MetronomeText()->bendTarget, (unsigned int)bendTarget);
		BUTTON_SetText(WM_GetDialogItem(window, ID_BEND_TARGET), label);
		WM_HWIN capture = WM_GetDialogItem(window, ID_BEND_RECAPTURE);
		if (metronomeRunning)
			WM_EnableWindow(capture);
		else
			WM_DisableWindow(capture);
		WM_InvalidateWindow(capture);
		WM_InvalidateWindow(WM_GetDialogItem(window, ID_BUTTON_METRONOME_TOGGLE));
		metronomePanelDirty = 0;
		return;
	}
	char bpm[4];

	if (metronomeLive.state == METRONOME_PENDING)
		strcpy(bpm, "-");
	else
		snprintf(bpm, sizeof(bpm), "%u", (unsigned int)(metronomeLive.bpm ?
			metronomeLive.bpm : metronomeProfiles[metronomeMode].bpm));
	TEXT_SetText(WM_GetDialogItem(window, ID_TEXT_METRONOME_BPM), bpm);
	for (int id = ID_BUTTON_METRONOME_METER; id <= ID_BUTTON_METRONOME_ACCENT; ++id)
		WM_InvalidateWindow(WM_GetDialogItem(window, id));
	WM_InvalidateWindow(WM_GetDialogItem(window, ID_BUTTON_METRONOME_TOGGLE));
	metronomePanelDirty = 0;
}

static void BendMetricsCallback(WM_MESSAGE *message)
{
	if (message->MsgId != WM_PAINT)
	{
		WM_DefaultProc(message);
		return;
	}
	const MetronomeStrings *s = MetronomeText();
	const MetronomeBendTelemetry *bend = &metronomeLive.bend;
	const uint8_t state = metronomeLive.state;
	const int tracking = state == METRONOME_PRACTICE && bend->status == METRONOME_BEND_TRACKING;
	const int result = tracking ? metronome_bend_result(bend->cents, bendTarget) : 0;
	const char *status = metronomeLinkError ? s->linkError : state != METRONOME_PRACTICE ? s->status[state] :
		tracking ? s->bendResult[result + 1] : s->bendStatus[bend->status];
	char delta[24] = "--", base[48];
	if (tracking)
		snprintf(delta, sizeof(delta), "%+d cents", (int)bend->cents);
	if (bend->base_decihz)
		snprintf(base, sizeof(base), "%s: %u.%u Hz", s->bendBase,
			(unsigned int)bend->base_decihz / 10u, (unsigned int)bend->base_decihz % 10u);
	else
		snprintf(base, sizeof(base), "%s: --", s->bendBase);

	GUI_RECT promptRect = {8, 12, 743, 52}, deltaRect = {8, 57, 743, 126};
	GUI_RECT statusRect = {8, 130, 743, 173}, baseRect = {8, 183, 743, 228};
	GUI_SetBkColor(SetUserColor(COLOR_BK));
	GUI_Clear();
	GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
	GUI_FillRoundedRect(0, 0, 751, 245, 14);
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawRoundedRect(0, 0, 751, 245, 14);
	GUI_SetTextMode(GUI_TM_TRANS);
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	GUI_SetFont(GUI_FONT_24B_1);
	GUI_DispStringInRect(s->bendPrompt[bend->base_decihz != 0], &promptRect, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_SetFont(&GUI_Fontmp100ENCNRegular60);
	GUI_DispStringInRect(delta, &deltaRect, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_SetFont(GUI_FONT_24B_1);
	GUI_SetColor(tracking && result == 0 ? METRO_TEAL : METRO_AMBER);
	GUI_DispStringInRect(status, &statusRect, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_SetFont(GUI_FONT_20B_1);
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect(base, &baseRect, GUI_TA_HCENTER | GUI_TA_VCENTER);
}

static void BendPanelCallback(WM_MESSAGE *message)
{
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
	{
		InitPracticeFooter(message->hWin);
		const int buttons[] = {ID_BUTTON_METRONOME_BACK, ID_BEND_TARGET, ID_BEND_RECAPTURE, ID_BUTTON_METRONOME_TOGGLE};
		for (unsigned int i = 0; i < GUI_COUNTOF(buttons); ++i)
			BUTTON_SetSkin(WM_GetDialogItem(message->hWin, buttons[i]), DrawMetronomeButton);
		WM_HWIN title = WM_GetDialogItem(message->hWin, ID_TEXT_METRONOME_TITLE);
		TEXT_SetFont(title, &GUI_Fontmp100ENCNRegular34);
		TEXT_SetTextColor(title, SetUserColor(COLOR_TEXT_LIGHT));
		TEXT_SetTextAlign(title, GUI_TA_HCENTER | GUI_TA_VCENTER);
		hWinMetronomeAnalysis = WM_CreateWindowAsChild(24, 84, 752, 246, message->hWin,
			WM_CF_SHOW | WM_CF_DISABLED, BendMetricsCallback, 0);
		LocalizeMetronomePanel(message->hWin);
		RefreshMetronomePanel(message->hWin);
		break;
	}
	case WM_PAINT:
		DrawMetronomeFrame();
		break;
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED && !PracticeFooterAction(WM_GetId(message->hWinSrc)))
			switch (WM_GetId(message->hWinSrc))
			{
			case ID_BUTTON_METRONOME_BACK: metronomePanelRequested = 0; break;
			case ID_BUTTON_METRONOME_TOGGLE: metronomeToggleRequested = 1; break;
			case ID_BEND_RECAPTURE: bendRecaptureRequested = metronomeRunning; break;
			case ID_BEND_TARGET:
				bendTarget = bendTarget == 300u ? 100u : bendTarget + 100u;
				metronomePanelDirty = 1;
				WM_InvalidateWindow(hWinMetronomeAnalysis);
				break;
			}
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

static void AdjustMetronomeBpm(int step)
{
	MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
	int bpm = profile->bpm + step;
	if (bpm < METRONOME_BPM_MIN)
		bpm = METRONOME_BPM_MIN;
	if (bpm > METRONOME_BPM_MAX)
		bpm = METRONOME_BPM_MAX;
	profile->bpm = (uint8_t)bpm;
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
		for (int id = ID_BUTTON_METRONOME_MINUS5; id <= ID_BUTTON_METRONOME_PLUS5; ++id)
			BUTTON_SetSkin(WM_GetDialogItem(message->hWin, id), DrawMetronomeButton);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_TRAINING), DrawMetronomeButton);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_TOGGLE), DrawMetronomeButton);
		if (metronomeMode == PRACTICE_PALM_MUTE)
		{
			for (int i = 0; i < (int)GUI_COUNTOF(palmMutePatterns); ++i)
			{
				WM_HWIN button = WM_GetDialogItem(message->hWin, ID_PALM_PATTERN_FIRST + i);
				BUTTON_SetSkin(button, DrawMetronomeButton);
				BUTTON_SetText(button, palmMutePatterns[i]);
			}
		}
		for (int id = ID_BUTTON_METRONOME_METER; id <= ID_BUTTON_METRONOME_ACCENT; ++id)
			BUTTON_SetSkin(WM_GetDialogItem(message->hWin, id), DrawMetronomeButton);

		InitPracticeFooter(message->hWin);
		WM_HWIN calibrate = WM_GetDialogItem(message->hWin, ID_PRACTICE_CALIBRATE);
		if (PracticeHasCalibration())
		{
			BUTTON_SetSkin(calibrate, DrawMetronomeButton);
			WM_SetSize(WM_GetDialogItem(message->hWin, ID_TEXT_METRONOME_TITLE), 249, 46);
		}
		else
			WM_HideWindow(calibrate);
		if (metronomeMode != PRACTICE_SPEED_TRAINER && !PracticeHasCountIn())
			WM_HideWindow(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_TRAINING));
		if (metronomeMode == PRACTICE_EXERCISES)
		{
			WM_HideWindow(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_METER));
			WM_HideWindow(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_ACCENT));
			WM_MoveWindow(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_SUBDIVISION), -383, 0);
		}
		UpdateMetronomeLive(&metronomeLive, metronomeLinkError);
		hWinMetronomeDots = WM_CreateWindowAsChild(METRO_DOTS_X, METRO_DOTS_Y, MetronomeDotsWidth(), METRO_DOTS_H,
			message->hWin, WM_CF_SHOW | WM_CF_DISABLED,
			metronomeMode == PRACTICE_PALM_MUTE ? PalmMuteMonitorCallback : MetronomeDotsCallback, 0);
		if (metronomeMode != PRACTICE_PALM_MUTE && metronomeProfiles[metronomeMode].analysis != METRONOME_ANALYSIS_NONE)
			hWinMetronomeAnalysis = WM_CreateWindowAsChild(METRO_ANALYSIS_X, METRO_DOTS_Y, METRO_SPLIT_W, METRO_DOTS_H,
				message->hWin, WM_CF_SHOW | WM_CF_DISABLED, MetronomeAnalysisCallback, 0);
		LocalizeMetronomePanel(message->hWin);
		RefreshMetronomePanel(message->hWin);
		break;
	}
	case WM_PAINT:
		DrawMetronomeHeader();
		if (metronomeMode == PRACTICE_EXERCISES)
			DrawPracticeTab();
		break;
	case WM_NOTIFY_PARENT:
	{
		const int id = WM_GetId(message->hWinSrc);
		if (message->Data.v != WM_NOTIFICATION_RELEASED || PracticeFooterAction(id))
			break;
		if (metronomeMode == PRACTICE_PALM_MUTE && id >= ID_PALM_PATTERN_FIRST &&
			id < ID_PALM_PATTERN_FIRST + (int)GUI_COUNTOF(palmMutePatterns))
		{
			uint8_t previous = palmMutePattern;
			palmMutePattern = id - ID_PALM_PATTERN_FIRST;
			if (previous != palmMutePattern)
			{
				WM_InvalidateWindow(WM_GetDialogItem(message->hWin, ID_PALM_PATTERN_FIRST + previous));
				WM_InvalidateWindow(message->hWinSrc);
				WM_InvalidateWindow(hWinMetronomeDots);
			}
			break;
		}

		switch (id)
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
		case ID_PRACTICE_CALIBRATE:
			if (PracticeHasCalibration())
				calibrationRequested = 1;
			return;
		case ID_BUTTON_METRONOME_TRAINING:
			if (PracticeHasCountIn())
				metronomePickerRequested = METRO_PICK_LEAD;
			else
				metronomeTrainingRequested = 1;
			return;
		case ID_BUTTON_METRONOME_METER:
		case ID_BUTTON_METRONOME_SUBDIVISION:
		case ID_BUTTON_METRONOME_SOUND:
		case ID_BUTTON_METRONOME_ACCENT:
			metronomePickerRequested = MetronomePanelPicker(id);
			return;
		default:
			return;
		}
		metronomePanelDirty = 1;
		break;
	}
	default:
		WM_DefaultProc(message);
		break;
	}
}

static void RefreshMetronomeTraining(WM_HWIN window)
{
	const MetronomeStrings *s = MetronomeText();
	BUTTON_SetText(WM_GetDialogItem(window, ID_METRO_TRAINING_BACK), s->back);
	BUTTON_SetText(WM_GetDialogItem(window, ID_METRO_TRAINING_APPLY), s->apply);
	for (int mode = METRONOME_RAMP_NONE; mode <= METRONOME_RAMP_MINUTES; ++mode)
		BUTTON_SetText(WM_GetDialogItem(window, ID_METRO_MODE_FIRST + mode), s->modes[mode]);
	for (int field = 0; field < 3; ++field)
	{
		WM_HWIN item = WM_GetDialogItem(window, ID_METRO_FIELD_FIRST + field);
		if (metronomeDraft.mode == METRONOME_RAMP_NONE)
			WM_DisableWindow(item);
		else
			WM_EnableWindow(item);
	}
	for (int id = ID_METRO_MODE_FIRST; id < ID_METRO_TRAINING_APPLY; ++id)
		WM_InvalidateWindow(WM_GetDialogItem(window, id));
	WM_InvalidateWindow(window);
}

static void DrawMetronomeTraining(void)
{
	const MetronomeStrings *s = MetronomeText();
	GUI_RECT title = {185, 7, 615, 61};
	GUI_RECT first = {36, 342, 763, 369};
	GUI_RECT second = {36, 369, 763, 398};
	char lead[40], ramp[96], summary[150];
	uint8_t cap = metronomeDraft.max_bpm ? metronomeDraft.max_bpm : METRONOME_BPM_MAX;

	DrawMetronomeFrame();
	GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
	GUI_SetFont(GUI_FONT_24B_1);
	GUI_DispStringInRect(s->training, &title, GUI_TA_HCENTER | GUI_TA_VCENTER);
	GUI_SetColor(METRO_MUTED);
	GUI_SetFont(GUI_FONT_16_1);
	GUI_DispStringAt(s->rampLabel, 24, 84);
	GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
	GUI_FillRoundedRect(24, 337, 775, 401, 10);
	GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
	GUI_DrawRoundedRect(24, 337, 775, 401, 10);

	const char *rampText = s->modes[0];
	if (metronomeDraft.mode != METRONOME_RAMP_NONE)
	{
		if (metronomeProfiles[metronomeMode].bpm >= cap)
			rampText = s->noRampAtCap;
		else
		{
			char interval[24];
			MetronomeFormatTrainingValue(interval, sizeof(interval), METRO_PICK_INTERVAL, metronomeDraft.interval);
			snprintf(ramp, sizeof(ramp), s->rampSummary, (unsigned int)metronomeDraft.step, interval, (unsigned int)cap);
			rampText = ramp;
		}
	}
	const char *firstLine = rampText;
	if (metronomeDraft.lead_in)
	{
		char bars[24];
		MetronomeFormatTrainingValue(bars, sizeof(bars), METRO_PICK_LEAD, metronomeDraft.lead_in);
		snprintf(lead, sizeof(lead), s->leadSummary, bars);
		snprintf(summary, sizeof(summary), "%s · %s", lead, rampText);
		firstLine = summary;
	}
	GUI_SetColor(METRO_MUTED);
	GUI_DispStringInRect(firstLine, &first, GUI_TA_HCENTER | GUI_TA_VCENTER);

	const char *secondLine = s->unlimitedSummary;
	if (metronomeDraft.duration_minutes)
	{
		char time[8];
		MetronomeFormatTime(time, sizeof(time), metronomeDraft.duration_minutes * 60u);
		snprintf(summary, sizeof(summary), metronomeDraft.lead_in ? s->durationLeadSummary : s->durationSummary, time);
		secondLine = summary;
		GUI_SetColor(METRO_AMBER);
	}
	GUI_DispStringInRect(secondLine, &second, GUI_TA_HCENTER | GUI_TA_VCENTER);
}

static void MetronomeTrainingCallback(WM_MESSAGE *message)
{
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
		for (int id = ID_METRO_TRAINING_BACK; id <= ID_METRO_TRAINING_APPLY; ++id)
			BUTTON_SetSkin(WM_GetDialogItem(message->hWin, id), DrawMetronomeButton);
		RefreshMetronomeTraining(message->hWin);
		break;
	case WM_PAINT:
		DrawMetronomeTraining();
		break;
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED)
		{
			int id = WM_GetId(message->hWinSrc);
			if (id == ID_METRO_TRAINING_BACK)
				metronomeTrainingRequested = 0;
			else if (id == ID_METRO_TRAINING_APPLY && metronome_valid_training(&metronomeDraft))
			{
				metronomeProfiles[metronomeMode].training = metronomeDraft;
				metronomeTrainingRequested = 0;
			}
			else if (id >= ID_METRO_MODE_FIRST && id < ID_METRO_FIELD_FIRST)
			{
				uint8_t mode = id - ID_METRO_MODE_FIRST;
				if (mode != metronomeDraft.mode)
				{
					metronomeDraft.interval = mode == METRONOME_RAMP_MEASURES ? 4u :
						(mode == METRONOME_RAMP_MINUTES ? 1u : 0u);
					metronomeDraft.step = mode ? (metronomeDraft.step ? metronomeDraft.step : 5u) : 0u;
					if (!mode)
						metronomeDraft.max_bpm = 0;
					metronomeDraft.mode = mode;
					RefreshMetronomeTraining(message->hWin);
				}
			}
			else if (id >= ID_METRO_FIELD_FIRST && id < ID_METRO_TRAINING_APPLY &&
				(metronomeDraft.mode || id >= ID_METRO_FIELD_FIRST + 3))
				metronomePickerRequested = METRO_PICK_INTERVAL + id - ID_METRO_FIELD_FIRST;
		}
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

static uint8_t MetronomePickerOptionCount(void)
{
	switch (metronomePicker)
	{
	case METRO_PICK_METER: return METRONOME_METER_COUNT;
	case METRO_PICK_SUBDIVISION: return METRONOME_SUBDIVISION_COUNT;
	case METRO_PICK_SOUND: return METRONOME_SOUND_COUNT;
	case METRO_PICK_ACCENT: return 2;
	case METRO_PICK_BURST:
	case METRO_PICK_REST: return METRONOME_BURST_OPTION_COUNT;
	case METRO_PICK_EXERCISE: return GUI_COUNTOF(practiceExercises);
	case METRO_PICK_LEAD: return METRONOME_LEAD_IN_MAX + 1;
	default: return 0; /* Other fields use a numeric picker. */
	}
}

static void MetronomePickerOptionText(uint8_t option, char *value, unsigned int size)
{
	const MetronomeStrings *s = MetronomeText();
	switch (metronomePicker)
	{
	case METRO_PICK_METER: snprintf(value, size, "%s", metronomeMeters[option]); break;
	case METRO_PICK_SUBDIVISION: snprintf(value, size, "%s", s->notes[option]); break;
	case METRO_PICK_SOUND: snprintf(value, size, "%s", s->sounds[option]); break;
	case METRO_PICK_ACCENT: snprintf(value, size, "%s", s->accent[option]); break;
	case METRO_PICK_BURST:
	case METRO_PICK_REST:
	case METRO_PICK_EXERCISE: FormatPracticeOption(metronomePicker, option, value, size); break;
	default: MetronomeFormatTrainingValue(value, size, METRO_PICK_LEAD, option); break;
	}
}

static void MetronomePickerButton(WM_HWIN window, int id, int x, int y, int width, int height, const char *label)
{
	WM_HWIN item = BUTTON_CreateEx(x, y, width, height, window, WM_CF_SHOW, 0, id);
	if (item)
	{
		BUTTON_SetSkin(item, DrawMetronomeButton);
		BUTTON_SetText(item, label);
	}
}

static void LocalizeMetronomePicker(WM_HWIN window)
{
	uint8_t count = MetronomePickerOptionCount();
	for (uint8_t i = 0; i < count; ++i)
	{
		char label[32];
		MetronomePickerOptionText(i, label, sizeof(label));
		BUTTON_SetText(WM_GetDialogItem(window, MetronomeOptionId(i)), label);
	}
	BUTTON_SetText(WM_GetDialogItem(window, ID_METRO_PICKER_CANCEL), MetronomeText()->cancel);
	if (!count)
		BUTTON_SetText(WM_GetDialogItem(window, ID_METRO_NUMBER_ACCEPT), MetronomeText()->accept);
	WM_InvalidateWindow(window);
}

static void MetronomePickerCallback(WM_MESSAGE *message)
{
	uint8_t count = MetronomePickerOptionCount();
	const int grid = metronomePicker == METRO_PICK_EXERCISE;
	const int firstOption = MetronomeOptionId(0);
	int top = count >= 4 ? 18 : 61;
	int bottom = count >= 4 ? 462 : 418;
	const GUI_RECT valueRect = {250, 168, 550, 227};

	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
		for (int i = 0; i < count; ++i)
			MetronomePickerButton(message->hWin, MetronomeOptionId(i), 144 + (grid ? 264 * (i % 2) : 0),
				top + 70 + 59 * (grid ? i / 2 : i), grid ? 248 : 512, 51, "");
		if (!count)
		{
			MetronomePickerButton(message->hWin, ID_METRO_NUMBER_MINUS, 151, 167, 47, 60, "-5");
			MetronomePickerButton(message->hWin, ID_METRO_NUMBER_MINUS1, 202, 167, 47, 60, "-1");
			MetronomePickerButton(message->hWin, ID_METRO_NUMBER_PLUS1, 551, 167, 47, 60, "+1");
			MetronomePickerButton(message->hWin, ID_METRO_NUMBER_PLUS, 602, 167, 47, 60, "+5");
			MetronomePickerButton(message->hWin, ID_METRO_NUMBER_ACCEPT, 144, 262, 512, 53, "");
		}
		MetronomePickerButton(message->hWin, ID_METRO_PICKER_CANCEL, 144, bottom - 65, 512, 47, "");
		LocalizeMetronomePicker(message->hWin);
		break;
	case WM_PAINT:
	{
		const MetronomeStrings *s = MetronomeText();
		int training = metronomePicker >= METRO_PICK_INTERVAL;
		GUI_RECT title = {144, top + 9, 655, top + 59};
		/* Keep the underlying panel recognizable, without allowing taps through. */
		unsigned int alphaEnabled = GUI_EnableAlpha(1);
		GUI_SetColor(GUI_MAKE_ALPHA(192u, 0x00110d0au));
		GUI_FillRect(0, 0, 799, 479);
		GUI_EnableAlpha(alphaEnabled);
		GUI_SetColor(SetUserColor(COLOR_PRSET_BKCOLOR));
		GUI_FillRoundedRect(115, top, 685, bottom, 16);
		GUI_SetColor(SetUserColor(COLOR_BTN2_LINE));
		GUI_DrawRoundedRect(115, top, 685, bottom, 16);
		GUI_SetFont(GUI_FONT_24B_1);
		GUI_SetTextMode(GUI_TM_TRANS);
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
		const char *label = training ? s->fields[metronomePicker - METRO_PICK_INTERVAL] :
			metronomePicker >= METRO_PICK_BURST ? s->practiceLabels[metronomePicker - METRO_PICK_BURST] :
			s->choose[metronomePicker - METRO_PICK_METER];
		GUI_DispStringInRect(label, &title, GUI_TA_LEFT | GUI_TA_VCENTER);
		if (!count)
		{
			char value[32];
			GUI_RECT rect = valueRect;
			MetronomeFormatTrainingValue(value, sizeof(value), metronomePicker, metronomePickerValue);
			GUI_SetFont(GUI_FONT_32B_1);
			GUI_DispStringInRect(value, &rect, GUI_TA_HCENTER | GUI_TA_VCENTER);
		}
		break;
	}
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED)
		{
			int id = WM_GetId(message->hWinSrc);
			if (id == ID_METRO_PICKER_CANCEL)
				metronomePickerRequested = METRO_PICK_NONE;
			else if (count && id >= firstOption && id < firstOption + count)
			{
				uint8_t value = id - firstOption;
				MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
				switch (metronomePicker)
				{
				case METRO_PICK_METER: profile->meter = value; break;
				case METRO_PICK_SUBDIVISION: profile->subdivision = value; break;
				case METRO_PICK_SOUND: profile->sound = value; break;
				case METRO_PICK_ACCENT: profile->accent = value; break;
				case METRO_PICK_BURST: profile->pattern.burst_index = value; break;
				case METRO_PICK_REST: profile->pattern.rest_index = value; break;
				case METRO_PICK_EXERCISE:
					profile->exercise = value;
					WM_InvalidateRect(hWinMetronomePanel, &practiceTabRect);
					break;
				case METRO_PICK_LEAD:
					if (hWinMetronomeTraining)
						metronomeDraft.lead_in = value;
					else
						profile->training.lead_in = value;
					break;
				}
				metronomePanelDirty |= metronomePicker != METRO_PICK_LEAD || !hWinMetronomeTraining;
				metronomePickerRequested = METRO_PICK_NONE;
			}
			else if (!count && id == ID_METRO_NUMBER_ACCEPT)
			{
				switch (metronomePicker)
				{
				case METRO_PICK_INTERVAL: metronomeDraft.interval = metronomePickerValue; break;
				case METRO_PICK_STEP: metronomeDraft.step = metronomePickerValue; break;
				case METRO_PICK_CAP:
					metronomeDraft.max_bpm = metronomePickerValue == METRONOME_BPM_MAX ? 0u : metronomePickerValue;
					break;
				case METRO_PICK_DURATION:
					if (hWinMetronomeTraining)
						metronomeDraft.duration_minutes = metronomePickerValue;
					else
					{
						metronomeProfiles[metronomeMode].training.duration_minutes = metronomePickerValue;
						metronomePanelDirty = 1;
					}
					break;
				}
				metronomePickerRequested = METRO_PICK_NONE;
			}
			else if (!count && id >= ID_METRO_NUMBER_MINUS && id <= ID_METRO_NUMBER_PLUS)
			{
				int min = 1, max = METRONOME_RAMP_STEP_MAX;
				static const int deltas[] = {-5, -1, 1, 5};
				int value = metronomePickerValue + deltas[id - ID_METRO_NUMBER_MINUS];
				if (metronomePicker == METRO_PICK_INTERVAL)
					max = metronomeDraft.mode == METRONOME_RAMP_MINUTES ? METRONOME_RAMP_MINUTES_MAX : METRONOME_RAMP_MEASURES_MAX;
				else if (metronomePicker == METRO_PICK_CAP)
				{
					min = METRONOME_BPM_MIN;
					max = METRONOME_BPM_MAX;
				}
				else if (metronomePicker == METRO_PICK_DURATION)
				{
					min = 0;
					max = METRONOME_DURATION_MAX;
				}
				metronomePickerValue = value < min ? min : value > max ? max : value;
				WM_InvalidateRect(message->hWin, &valueRect);
			}
		}
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

static void CloseMetronomePicker(void)
{
	if (hWinMetronomePicker)
		GUI_EndDialog(hWinMetronomePicker, 0);
	hWinMetronomePicker = 0;
	metronomePicker = METRO_PICK_NONE;
}

static void ServiceMetronomeDialogs(void)
{
	static const GUI_WIDGET_CREATE_INFO pickerWindow[] = {
		{WINDOW_CreateIndirect, "", ID_WINDOW_METRO_PICKER, 0, 0, 800, 480, WM_CF_STAYONTOP | WM_CF_HASTRANS, 0, 0},
	};

	if (hWinMetronomePicker && !metronomePickerRequested)
	{
		CloseMetronomePicker();
		if (hWinMetronomeTraining)
			RefreshMetronomeTraining(hWinMetronomeTraining);
	}
	if (metronomeTrainingRequested && !hWinMetronomeTraining)
	{
		metronomeDraft = metronomeProfiles[metronomeMode].training;
		hWinMetronomeTraining = GUI_CreateDialogBox(metronomeTrainingWidgets, GUI_COUNTOF(metronomeTrainingWidgets),
			MetronomeTrainingCallback, hWinMetronomePanel, 0, 0);
		if (!hWinMetronomeTraining)
			metronomeTrainingRequested = 0;
	}
	else if (!metronomeTrainingRequested && hWinMetronomeTraining)
	{
		CloseMetronomePicker();
		metronomePickerRequested = METRO_PICK_NONE;
		GUI_EndDialog(hWinMetronomeTraining, 0);
		hWinMetronomeTraining = 0;
	}

	if (metronomePickerRequested && !hWinMetronomePicker)
	{
		metronomePicker = metronomePickerRequested;
		switch (metronomePicker)
		{
		case METRO_PICK_INTERVAL: metronomePickerValue = metronomeDraft.interval; break;
		case METRO_PICK_STEP: metronomePickerValue = metronomeDraft.step; break;
		case METRO_PICK_CAP: metronomePickerValue = metronomeDraft.max_bpm ? metronomeDraft.max_bpm : METRONOME_BPM_MAX; break;
		case METRO_PICK_DURATION:
			metronomePickerValue = hWinMetronomeTraining ? metronomeDraft.duration_minutes :
				metronomeProfiles[metronomeMode].training.duration_minutes;
			break;
		}
		WM_HWIN parent = hWinMetronomeTraining ? hWinMetronomeTraining : hWinMetronomePanel;
		hWinMetronomePicker = GUI_CreateDialogBox(pickerWindow, GUI_COUNTOF(pickerWindow),
			MetronomePickerCallback, parent, 0, 0);
		if (!hWinMetronomePicker)
			metronomePickerRequested = metronomePicker = METRO_PICK_NONE;
	}
}

static MetronomeSettings MetronomeRequest(uint8_t enabled)
{
	const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
	MetronomeSettings settings = {
		.config = metronome_pack_config(profile->bpm, profile->subdivision, profile->meter,
			profile->accent, profile->sound, enabled),
		.training = profile->training,
		.pattern = profile->pattern,
		.analysis = profile->analysis,
		.take_id = practiceTakeId,
		.volume = profile->volume,
		.picking_offset_ms = metronomeMode == PRACTICE_PICKING_COACH ? pickingOffsetMs : 0,
		.palm_muted_max = metronomeMode == PRACTICE_PALM_MUTE ? palmMutedMax : 0,
		.palm_open_min = metronomeMode == PRACTICE_PALM_MUTE ? palmOpenMin : 0
	};
	return settings;
}

/* Control SPI is synchronous. Call only in the state loop or in deinit, never
 * in a widget notification. If both attempts fail, the DSP lease expires.
 */
static uint8_t SendMetronomeStop(MetronomeTelemetry *live)
{
	MetronomeSettings settings = metronomeSent; /* The old take, even after profile edits. */
	MetronomeTelemetry reply;
	settings.config &= (uint16_t)~METRONOME_ENABLED;
	metronomeRunning = 0;
	metronomePollMissed = 0;
	uint8_t ok = ADSP_SetMetronome(&settings, 0, &reply) || ADSP_SetMetronome(&settings, 0, &reply);
	if (!settings.calibration)
	{
		if (ok)
			practice_stats_receive(&practiceStatistics[metronomeMode], settings.take_id, &reply, bendTarget);
		practice_stats_abandon(&practiceStatistics[metronomeMode]); /* Only flags partial if still open. */
	}
	if (live)
	{
		*live = metronome_no_telemetry(0);
		if (ok && reply.take.state == METRONOME_TAKE_COMPLETE)
			live->state = METRONOME_COMPLETE;
		else if (ok && reply.take.state == METRONOME_TAKE_EXPIRED)
			live->state = METRONOME_EXPIRED;
	}
	return ok;
}

static void ExchangeMetronomeRun(MetronomeSettings settings, uint32_t now, uint8_t start,
	MetronomeTelemetry *live, uint8_t *linkError)
{
	if (start)
	{
		settings.take_id = ++practiceTakeId;
		/* Record the attempted command before SPI: a lost Start reply does
		 * not mean that the DSP failed to start. Stop must address this ID. */
		metronomeSent = settings;
		if (!settings.calibration)
			practice_stats_begin(&practiceStatistics[metronomeMode], settings.take_id, settings.analysis);
	}
	metronomeLastSend = now;
	if (ADSP_SetMetronome(&settings, start, live))
	{
		metronomeSent = settings;
		if (!settings.calibration)
			practice_stats_receive(&practiceStatistics[metronomeMode], settings.take_id, live, bendTarget);
		metronomePollMissed = 0;
		*linkError = 0;
		metronomeRunning = live->state != METRONOME_COMPLETE && live->state != METRONOME_EXPIRED;
		if (live->state == METRONOME_EXPIRED)
			*linkError = !SendMetronomeStop(NULL);
	}
	else if (settings.analysis && !start && !metronomePollMissed)
	{
		/* Hide live pitch, articulation and calibration progress on link loss. */
		if (settings.analysis == METRONOME_ANALYSIS_BENDS || settings.analysis == METRONOME_ANALYSIS_PALM ||
			settings.calibration)
			*live = metronome_no_telemetry(settings.config);
		metronomePollMissed = 1;
		metronomeLastSend = GetSysTime();
	}
	else
	{
		SendMetronomeStop(live);
		*linkError = 1;
	}
}

static void RefreshPracticeCalibration(WM_HWIN window)
{
	const int es = PracticeSpanish();
	const int palm = metronomeMode == PRACTICE_PALM_MUTE;
	const int open = palm && calibrationHasMutedDraft;
	const char *action = metronomeRunning ? MetronomeText()->transport[1] :
		palm ? (open ? (es ? "Medir sin apagar" : "Capture open") : (es ? "Medir apagada" : "Capture muted")) :
		(es ? "Medir desfase" : "Measure offset");
	BUTTON_SetText(WM_GetDialogItem(window, ID_CAL_ACTION), action);
	WM_HWIN clear = WM_GetDialogItem(window, ID_CAL_CLEAR);
	BUTTON_SetText(clear, es ? "Borrar calibración" : "Clear calibration");
	WM_HWIN restart = WM_GetDialogItem(window, ID_CAL_RESTART_PALM);
	BUTTON_SetText(restart, es ? "Desde cero" : "Start over");
	if (metronomeRunning)
		WM_HideWindow(clear);
	else
		WM_ShowWindow(clear);
	if (open && !metronomeRunning)
		WM_ShowWindow(restart);
	else
		WM_HideWindow(restart);
	WM_InvalidateWindow(window);
}

static void DrawCalibrationLine(const char *text, int y)
{
	GUI_RECT row = {26, y, 773, y + 34};
	GUI_DispStringInRect(text, &row, GUI_TA_HCENTER | GUI_TA_VCENTER);
}

static void PracticeCalibrationCallback(WM_MESSAGE *message)
{
	const int es = PracticeSpanish();
	const int palm = metronomeMode == PRACTICE_PALM_MUTE;
	switch (message->MsgId)
	{
	case WM_INIT_DIALOG:
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_BACK), DrawMetronomeButton);
		BUTTON_SetText(WM_GetDialogItem(message->hWin, ID_BUTTON_METRONOME_BACK), MetronomeText()->back);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_CAL_ACTION), DrawMetronomeButton);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_CAL_CLEAR), DrawMetronomeButton);
		BUTTON_SetSkin(WM_GetDialogItem(message->hWin, ID_CAL_RESTART_PALM), DrawMetronomeButton);
		RefreshPracticeCalibration(message->hWin);
		break;
	case WM_PAINT:
	{
		const int open = palm && calibrationHasMutedDraft;
		char label[100];
		DrawMetronomeFrame();
		GUI_SetFont(&GUI_Fontmp100ENCNRegular34);
		GUI_SetColor(SetUserColor(COLOR_TEXT_LIGHT));
		DrawCalibrationLine(palm ? (es ? "Calibrar Palm Mute" : "Palm Mute calibration") :
			(es ? "Calibrar desfase" : "Timing calibration"), 17);
		GUI_SetFont(GUI_FONT_20_1);
		if (palm)
		{
			DrawCalibrationLine(es ? "Usa solo el Mi grave al aire (6ª cuerda)." : "Use only the low E string, unfretted.", 103);
			if (open)
				snprintf(label, sizeof(label), es ? "Levanta la palma: toca %u notas y deja que suenen." :
					"Lift your palm: play %u notes and let them ring.", METRONOME_PALM_CAL_STRIKES);
			else
				snprintf(label, sizeof(label), es ? "Apoya la palma junto al puente y toca %u notas apagadas." :
					"Rest your palm by the bridge and play %u muted notes.", METRONOME_PALM_CAL_STRIKES);
			DrawCalibrationLine(label, 143);
			DrawCalibrationLine(es ? "Deja al menos medio segundo entre notas. Toca solo esa cuerda." :
				"Leave at least half a second between notes. Mute the other strings.", 183);
			DrawCalibrationLine(open ? (es ? "Notas apagadas listas; falta medir sin apagar." : "Muted notes captured; open notes still needed.") :
				palmOpenMin ? (es ? "Referencia guardada en esta sesión" : "Reference saved for this session") :
				(es ? "Sin referencia guardada" : "No reference saved"), 301);
		}
		else
		{
			snprintf(label, sizeof(label), es ? "Escucha dos clics a %u BPM y luego toca con el clic." :
				"Listen to two clicks at %u BPM, then play along.", METRONOME_PICK_CAL_BPM);
			DrawCalibrationLine(label, 103);
			DrawCalibrationLine(es ? "Toca una nota por clic (negras), a un volumen cómodo." :
				"Play one single note per click (quarter notes) at a comfortable level.", 143);
			DrawCalibrationLine(es ? "El desfase combina el sistema y tu forma de tocar." :
				"The offset reflects both the system and your timing.", 183);
			snprintf(label, sizeof(label), es ? "Desfase aplicado a la puntuación: %+d ms" :
				"Offset applied to scoring: %+d ms", (int)pickingOffsetMs);
			DrawCalibrationLine(label, 301);
		}
		GUI_SetColor(METRO_MUTED);
		DrawCalibrationLine(es ? "Sin registro de resultados ni tiempo de práctica." : "No scoring or practice time is recorded.", 353);

		const char *status = "", *hint = "";
		GUI_SetFont(GUI_FONT_24B_1);
		GUI_SetColor(METRO_TEAL);
		if (metronomeRunning)
		{
			if (metronomePollMissed)
				status = MetronomeText()->status[METRONOME_PENDING];
			else if (!calibrationCount)
				status = es ? "Esperando la primera nota limpia..." : "Waiting for the first clean note...";
			else if (palm || calibrationCount == METRONOME_PICK_CAL_SAMPLES - 1u)
				status = es ? "Midiendo... sigue tocando." : "Measuring... keep playing.";
			else
			{
				snprintf(label, sizeof(label), es ? "Clics con una sola nota: %u" : "Clicks with a single note: %u", (unsigned int)calibrationCount);
				status = label;
			}
		}
		else if (calibrationPage == CAL_ACCEPTED)
			status = es ? "Calibración aplicada" : "Calibration applied";
		else if (calibrationPage == CAL_MUTED_DONE)
			status = es ? "Pulsa Medir sin apagar para seguir." : "Tap Capture open to continue.";
		else if (calibrationPage == CAL_CANCELED)
			status = es ? "Medición cancelada" : "Measurement canceled";
		else if (calibrationPage != CAL_INTRO)
		{
			GUI_SetColor(METRO_AMBER);
			switch (calibrationPage)
			{
			case CAL_TOO_FEW:
				status = es ? "No se detectaron suficientes notas limpias" : "Not enough clean attacks detected";
				hint = palm ? (es ? "Toca un poco más fuerte y separa las notas." : "Pick a little louder and space the notes apart.") :
					(es ? "Toca una nota clara por clic; sigue hasta que termine." : "Play one clear note per click until the measurement ends.");
				break;
			case CAL_TIMING_UNSTEADY:
				status = es ? "Ritmo irregular o desfase fuera de rango" : "Timing varied or offset was out of range";
				hint = es ? "Sigue el clic de cerca sin adelantar ni retrasar la nota a propósito." :
					"Stay close to the click; don't deliberately play ahead or behind.";
				break;
			case CAL_PALM_UNSTEADY:
				status = es ? "La duración de las notas varió demasiado" : "The notes' decay varied too much";
				hint = es ? "Repite con la misma posición de la palma en cada nota." : "Retry with the same palm position for each note.";
				break;
			case CAL_PALM_SEPARATION:
				status = es ? "Poca diferencia entre apagadas y abiertas" : "Muted and open notes didn't differ enough";
				hint = es ? "Levanta bien la palma, o empieza de cero apagando más." : "Lift your palm fully, or start over with more damping.";
				break;
			case CAL_LINK_ERROR:
				status = MetronomeText()->linkError;
				break;
			}
		}
		DrawCalibrationLine(status, 237);
		GUI_SetFont(GUI_FONT_20_1);
		DrawCalibrationLine(hint, 269);
		break;
	}
	case WM_NOTIFY_PARENT:
		if (message->Data.v == WM_NOTIFICATION_RELEASED)
		{
			const int id = WM_GetId(message->hWinSrc);
			if (id == ID_BUTTON_METRONOME_BACK)
				calibrationRequested = 0;
			else if (id == ID_CAL_ACTION)
				calibrationAction = metronomeRunning ? CAL_ACTION_STOP : CAL_ACTION_START;
			else if (id == ID_CAL_CLEAR && !metronomeRunning)
				calibrationAction = CAL_ACTION_CLEAR;
			else if (id == ID_CAL_RESTART_PALM && !metronomeRunning && calibrationHasMutedDraft)
				calibrationAction = CAL_ACTION_RESTART_PALM;
		}
		break;
	default:
		WM_DefaultProc(message);
		break;
	}
}

static MetronomeSettings CalibrationRequest(void)
{
	MetronomeSettings settings = MetronomeRequest(1);
	settings.training = (MetronomeTraining){0};
	settings.picking_offset_ms = 0;
	settings.palm_muted_max = settings.palm_open_min = 0;
	if (metronomeMode == PRACTICE_PALM_MUTE)
		settings.calibration = calibrationHasMutedDraft ? METRONOME_CAL_PALM_OPEN : METRONOME_CAL_PALM_MUTED;
	else
	{
		const MetronomeProfile *profile = &metronomeProfiles[metronomeMode];
		settings.calibration = METRONOME_CAL_PICKING;
		settings.config = metronome_pack_config(METRONOME_PICK_CAL_BPM, 0, profile->meter,
			profile->accent, profile->sound, 1);
	}
	return settings;
}

static void ClosePracticeCalibration(void)
{
	if (metronomeRunning && metronomeSent.calibration)
		metronomeLinkError = !SendMetronomeStop(NULL);
	if (hWinPracticeCalibration)
		GUI_EndDialog(hWinPracticeCalibration, 0);
	hWinPracticeCalibration = 0;
	calibrationRequested = calibrationAction = calibrationPage = calibrationCount = 0;
	calibrationMutedDraft = calibrationHasMutedDraft = 0;
}

/* Returns whether the guide owns the panel for this iteration. No widget
 * callback performs SPI, and no calibration take is passed to statistics. */
static int ServicePracticeCalibration(void)
{
	if (!calibrationRequested)
	{
		if (hWinPracticeCalibration)
		{
			ClosePracticeCalibration();
			if (hWinMetronomeDots)
				WM_InvalidateWindow(hWinMetronomeDots);
		}
		return 0;
	}
	if (!hWinPracticeCalibration)
	{
		calibrationPage = CAL_INTRO;
		if (metronomeRunning || metronomeLive.state == METRONOME_COMPLETE)
		{
			const uint8_t error = !SendMetronomeStop(NULL);
			calibrationPage = error ? CAL_LINK_ERROR : CAL_INTRO;
			MetronomeTelemetry stopped = metronome_no_telemetry(0);
			UpdateMetronomeLive(&stopped, error);
			RefreshMetronomePanel(hWinMetronomePanel);
		}
		hWinPracticeCalibration = GUI_CreateDialogBox(practiceCalibrationWidgets, GUI_COUNTOF(practiceCalibrationWidgets),
			PracticeCalibrationCallback, hWinMetronomePanel, 0, 0);
		if (!hWinPracticeCalibration)
			calibrationRequested = 0;
		return 1;
	}

	const uint8_t action = calibrationAction;
	const uint8_t previousCount = calibrationCount, previousMissed = metronomePollMissed;
	const uint8_t previousPage = calibrationPage, wasRunning = metronomeRunning;
	const uint32_t now = GetSysTime();
	calibrationAction = CAL_ACTION_NONE;
	if (!metronomeRunning && (action == CAL_ACTION_CLEAR || action == CAL_ACTION_RESTART_PALM))
	{
		if (action == CAL_ACTION_CLEAR)
		{
			if (metronomeMode == PRACTICE_PICKING_COACH)
				pickingOffsetMs = 0;
			else
				palmMutedMax = palmOpenMin = 0;
		}
		calibrationPage = CAL_INTRO;
		calibrationCount = calibrationMutedDraft = calibrationHasMutedDraft = 0;
	}
	else if (action == CAL_ACTION_STOP && metronomeRunning)
	{
		calibrationPage = SendMetronomeStop(NULL) ? CAL_CANCELED : CAL_LINK_ERROR;
		calibrationCount = calibrationMutedDraft = calibrationHasMutedDraft = 0;
	}
	else if ((action == CAL_ACTION_START && !metronomeRunning) || (metronomeRunning &&
		now - metronomeLastSend >= (metronomePollMissed ? METRO_ANALYSIS_RETRY_MS : METRONOME_REFRESH_MS)))
	{
		const uint8_t start = !metronomeRunning;
		MetronomeSettings settings = start ? CalibrationRequest() : metronomeSent;
		if (start)
			calibrationPage = CAL_INTRO;
		MetronomeTelemetry live = metronome_no_telemetry(settings.config);
		uint8_t error = 0;
		ExchangeMetronomeRun(settings, now, start, &live, &error);
		calibrationCount = live.calibration.count;
		if (!metronomeRunning)
			calibrationPage = CAL_LINK_ERROR;
		else if (live.calibration.state == METRONOME_CAL_READY || live.calibration.state == METRONOME_CAL_REJECTED)
		{
			MetronomeTelemetry stopped;
			if (!SendMetronomeStop(&stopped) || stopped.state == METRONOME_EXPIRED)
				calibrationPage = CAL_LINK_ERROR;
			else if (live.calibration.state == METRONOME_CAL_REJECTED)
			{
				const uint8_t picking = settings.calibration == METRONOME_CAL_PICKING;
				const uint8_t required = picking ? METRONOME_PICK_CAL_SAMPLES : METRONOME_PALM_CAL_SAMPLES;
				calibrationPage = calibrationCount < required ? CAL_TOO_FEW : picking ? CAL_TIMING_UNSTEADY : CAL_PALM_UNSTEADY;
			}
			else if (settings.calibration == METRONOME_CAL_PICKING)
			{
				pickingOffsetMs = (int8_t)live.calibration.value;
				calibrationPage = CAL_ACCEPTED;
			}
			else if (settings.calibration == METRONOME_CAL_PALM_MUTED)
			{
				calibrationMutedDraft = (uint8_t)live.calibration.value;
				calibrationHasMutedDraft = 1;
				calibrationPage = CAL_MUTED_DONE;
			}
			else if (metronome_valid_palm_reference(calibrationMutedDraft, (uint8_t)live.calibration.value))
			{
				palmMutedMax = calibrationMutedDraft;
				palmOpenMin = (uint8_t)live.calibration.value;
				calibrationMutedDraft = calibrationHasMutedDraft = 0;
				calibrationPage = CAL_ACCEPTED;
			}
			else
				calibrationPage = CAL_PALM_SEPARATION;
		}
	}
	if (action || calibrationCount != previousCount || metronomePollMissed != previousMissed ||
		calibrationPage != previousPage || metronomeRunning != wasRunning)
		RefreshPracticeCalibration(hWinPracticeCalibration);
	return 1;
}

static void ServiceMetronomePanel(void)
{
	uint32_t now = GetSysTime();
	MetronomeSettings settings = MetronomeRequest(1);
	MetronomeTelemetry live = metronomeLive;
	uint8_t linkError = metronomeLinkError;
	uint8_t toggle = metronomeToggleRequested;
	uint8_t wasRunning = metronomeRunning;
	uint8_t changed = !metronome_same_take(&settings, &metronomeSent);
	uint8_t volumeChanged = settings.volume != metronomeSent.volume;
	uint8_t recapture = bendRecaptureRequested && metronomeRunning;
	metronomeToggleRequested = bendRecaptureRequested = 0;

	if (toggle && metronomeRunning)
		linkError = !SendMetronomeStop(&live);
	else if (toggle || recapture || (metronomeRunning && changed))
	{
		/* Close settings edits and recaptures like Stop + Start. Do not
		 * implicitly start again if completion/expiry beat the edit. */
		if (wasRunning)
			linkError = !SendMetronomeStop(&live);
		if (!wasRunning || (!linkError && live.state != METRONOME_COMPLETE && live.state != METRONOME_EXPIRED))
			ExchangeMetronomeRun(settings, GetSysTime(), 1, &live, &linkError);
	}
	else if (metronomeRunning && ((volumeChanged && !metronomePollMissed) || now - metronomeLastSend >=
		(metronomePollMissed ? METRO_ANALYSIS_RETRY_MS : METRONOME_REFRESH_MS)))
		ExchangeMetronomeRun(settings, now, 0, &live, &linkError);
	else if (!metronomeRunning && changed)
		live = metronome_no_telemetry(0);

	metronomePanelDirty |= wasRunning != metronomeRunning;
	UpdateMetronomeLive(&live, linkError);
	if (metronomePanelDirty)
	{
		RefreshMetronomePanel(hWinMetronomePanel);
		if (hWinPracticeDetails && practiceDetailsRequested == 2)
			LocalizePracticeStatistics(hWinPracticeDetails);
	}
	ServiceMetronomeDialogs();
}

static void CloseMetronomePanel(void)
{
	ClosePracticeCalibration();
	metronomePanelRequested = 0;
	metronomeToggleRequested = bendRecaptureRequested = 0;
	metronomeTrainingRequested = 0;
	metronomePickerRequested = METRO_PICK_NONE;
	if (metronomeRunning || metronomeLive.state == METRONOME_COMPLETE)
		metronomeLinkError = !SendMetronomeStop(NULL);

	practiceDetailsRequested = 0;
	ServicePracticeDetails();
	CloseMetronomePicker();
	if (hWinMetronomeTraining)
		GUI_EndDialog(hWinMetronomeTraining, 0);
	hWinMetronomeTraining = 0;
	metronomeLive = metronome_no_telemetry(0);
	if (hWinMetronomePanel)
	{
		GUI_EndDialog(hWinMetronomePanel, 0);
		hWinMetronomePanel = 0;
		hWinMetronomeDots = 0;
		hWinMetronomeAnalysis = 0;
	}
}

static void ClosePracticeLab(void)
{
	practiceLabRequested = 0;
	CloseMetronomePanel();
	if (hWinPracticeLab)
	{
		GUI_EndDialog(hWinPracticeLab, 0);
		hWinPracticeLab = 0;
	}
}

/* Create and close overlays after emWin dispatches touch notifications. */
static void ServicePracticeLab(void)
{
	if (!practiceLabRequested)
	{
		if (hWinPracticeLab)
			ClosePracticeLab();
	}
	else if (!hWinPracticeLab)
	{
		hWinPracticeLab = GUI_CreateDialogBox(practiceLabWidgets, GUI_COUNTOF(practiceLabWidgets),
			PracticeLabCallback, hWinGlobalWork, 0, 0);
		if (!hWinPracticeLab)
			practiceLabRequested = 0;
	}
	else if (!metronomePanelRequested)
	{
		if (hWinMetronomePanel)
			CloseMetronomePanel();
	}
	else if (!hWinMetronomePanel)
	{
		if (metronomeMode == PRACTICE_BEND_TRAINER)
			hWinMetronomePanel = GUI_CreateDialogBox(bendPanelWidgets, GUI_COUNTOF(bendPanelWidgets),
				BendPanelCallback, hWinPracticeLab, 0, 0);
		else if (metronomeMode == PRACTICE_PALM_MUTE)
			hWinMetronomePanel = GUI_CreateDialogBox(palmMutePanelWidgets, GUI_COUNTOF(palmMutePanelWidgets),
				MetronomePanelCallback, hWinPracticeLab, 0, 0);
		else
			hWinMetronomePanel = GUI_CreateDialogBox(metronomePanelWidgets, GUI_COUNTOF(metronomePanelWidgets),
				MetronomePanelCallback, hWinPracticeLab, 0, 0);
		if (!hWinMetronomePanel)
			metronomePanelRequested = 0;
	}
	else if (!ServicePracticeCalibration())
	{
		ServiceMetronomePanel();
		ServicePracticeDetails();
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
		if (send_msg != 0xff && WM_GetActiveWindow() == hWinGlobalWork)
		{
			const int left = GlobalRectXY[konb_id + 7][0];
			const int right = GlobalRectXY[konb_id + 7][2];
			const int x = pState->x < left ? left : pState->x > right ? right : pState->x;
			/* WM_SendMessage dispatches synchronously. A static pointer with
			 * no backing object wrote to address zero on the first gesture. */
			WM_MESSAGE message = {0};
			message.Data.v = (x - left) * 100 / (right - left);
			message.MsgId = MY_MESSAGE_1 + send_msg + konb_id * 4;
			WM_SendMessage(hWinGlobalWork, &message);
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

		hItem = WM_GetDialogItem(pMsg->hWin, ID_BUTTON_PRACTICE_LAB);
		BUTTON_SetText(hItem, MetronomeText()->labMenu);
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
		if (practiceLabRequested || hWinPracticeLab)
		{
			break;
		}
		Id = WM_GetId(pMsg->hWinSrc);
		NCode = pMsg->Data.v;
		switch (Id)
		{
		case ID_BUTTON_PRACTICE_LAB:
			if (NCode == WM_NOTIFICATION_RELEASED)
			{
				practiceLabRequested = 1;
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
	if (!hWinPracticeLab)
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
		hItem = WM_GetDialogItem(hWinGlobalWork, ID_BUTTON_PRACTICE_LAB);
		BUTTON_SetText(hItem, MetronomeText()->labMenu);
		if (hWinPracticeLab)
			LocalizePracticeLab(hWinPracticeLab);
		if (hWinMetronomePanel)
		{
			LocalizeMetronomePanel(hWinMetronomePanel);
			if (hWinMetronomeDots)
				WM_InvalidateWindow(hWinMetronomeDots);
			if (hWinMetronomeAnalysis)
				WM_InvalidateWindow(hWinMetronomeAnalysis);
			if (hWinMetronomeTraining)
				RefreshMetronomeTraining(hWinMetronomeTraining);
			if (hWinMetronomePicker)
				LocalizeMetronomePicker(hWinMetronomePicker);
			if (hWinPracticeDetails && practiceDetailsRequested == 2)
				LocalizePracticeStatistics(hWinPracticeDetails);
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
	else
	{
		ServicePracticeLab();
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
	ClosePracticeLab();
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

		if (!hWinPracticeLab && is_para_slide)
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
