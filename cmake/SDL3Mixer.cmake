# SDL_mixer 3.2.6 forces TiMidity to 800% gain. Its S32 output wraps
# peaks at that gain, producing noise even when the track volume is low.
# Leave headroom for the game's patch bank and use saturating S16 output.
FetchContent_GetProperties(SDL3_mixer SOURCE_DIR sdl3_mixer_source_dir)
set(timidity_decoder "${sdl3_mixer_source_dir}/src/decoder_timidity.c")
file(READ "${timidity_decoder}" timidity_source)
string(REPLACE
    "SDL_AUDIO_S32;   // timidity wants to do Sint32, and converts to other formats internally from Sint32."
    "SDL_AUDIO_S16;"
    timidity_patched "${timidity_source}")
string(REPLACE "Sint32 samples[SAMPLES_PER_DECODE" "Sint16 samples[SAMPLES_PER_DECODE"
       timidity_patched "${timidity_patched}")
string(REGEX REPLACE "Timidity_SetVolume\\(tdata->song, 800\\);[^\n]*" "Timidity_SetVolume(tdata->song, 25);"
       timidity_patched "${timidity_patched}")
if(NOT timidity_patched STREQUAL timidity_source)
    file(WRITE "${timidity_decoder}" "${timidity_patched}")
endif()
