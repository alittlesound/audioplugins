#define PLUG_NAME "Alloy"
#define PLUG_MFR "alittlesound"
#define PLUG_VERSION_HEX 0x00010000
#define PLUG_VERSION_STR "1.0.0"
#define PLUG_UNIQUE_ID 'AlLy'
#define PLUG_MFR_ID 'Alts'
#define PLUG_URL_STR "https://github.com/alittlesound/audioplugins"
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 alittlesound. MIT licence. Oscillator DSP by Emilie Gillet (MIT)."
#define PLUG_CLASS_NAME Alloy

#define BUNDLE_NAME "Alloy"
#define BUNDLE_MFR "alittlesound"
#define BUNDLE_DOMAIN "com"

#define PLUG_CHANNEL_IO "0-2"

#define PLUG_LATENCY 0
#define PLUG_TYPE 1
#define PLUG_DOES_MIDI_IN 1
#define PLUG_DOES_MIDI_OUT 0
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
// The layout's size; the window is this times the scale (Alloy.h). At "100%" (0.75): 1200 x 648, drawer open 1200 x 1116.
#define PLUG_WIDTH 1600
#define PLUG_HEIGHT 864
#define PLUG_FPS 30
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 0

#define SHARED_RESOURCES_SUBPATH "Alloy"

#define AUV2_ENTRY Alloy_Entry
#define AUV2_ENTRY_STR "Alloy_Entry"
#define AUV2_FACTORY Alloy_Factory
#define AUV2_VIEW_CLASS Alloy_View
#define AUV2_VIEW_CLASS_STR "Alloy_View"

#define AAX_TYPE_IDS 'AlLy'
#define AAX_PLUG_MFR_STR "alittlesound"
#define AAX_PLUG_NAME_STR "Alloy\nKNTS"
#define AAX_DOES_AUDIOSUITE 0
#define AAX_PLUG_CATEGORY_STR "Synth"
#define AAX_AOS_STRS ""
#define VST3_SUBCATEGORY "Instrument|Synth"
#define CLAP_MANUAL_URL "https://github.com/alittlesound/audioplugins"
#define CLAP_SUPPORT_URL "https://github.com/alittlesound/audioplugins/issues"
#define CLAP_DESCRIPTION "Digital oscillator voice: 48 models, up to four notes, envelope and eight LFOs"
#define CLAP_FEATURES "instrument", "synthesizer"

#define APP_NUM_CHANNELS 2
#define APP_N_VECTOR_WAIT 0
#define APP_MULT 1
#define APP_COPY_AUV3 0
#define APP_SIGNAL_VECTOR_SIZE 64

#define FONT_REGULAR_FN "TitilliumWeb-Regular.ttf"
#define FONT_SEMIBOLD_FN "TitilliumWeb-SemiBold.ttf"
#define FONT_BOLD_FN "TitilliumWeb-Bold.ttf"
