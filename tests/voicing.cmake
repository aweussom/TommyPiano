# The two CLI presets must reproduce explicit settings. Exercise overrides
# on both sides of --voicing. Run inside the CTest build directory.
function(check_voicing name)
    set(common note 60 105 .28)
    set(flags --threads 1 --partials 256 --gain .18 --tail 0)
    set(explicit "voicing-${name}-explicit.wav")
    set(preset "voicing-${name}-preset.wav")
    execute_process(COMMAND "${PIANO}" ${common} "${explicit}" ${flags} ${ARGN}
                    --room .6 --mechanics .9 RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Could not render explicit ${name} settings")
    endif()
    execute_process(COMMAND "${PIANO}" ${common} "${preset}" ${flags}
                    --room .6 --voicing "${name}" --mechanics .9 RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Could not render ${name} preset")
    endif()
    file(SHA256 "${explicit}" first)
    file(SHA256 "${preset}" second)
    if(NOT first STREQUAL second)
        message(FATAL_ERROR "Preset ${name} produced different audio from explicit settings")
    endif()
endfunction()

check_voicing(bright --hardness 1.94 --coupling .97 --decay 1.28 --touch 2.1
              --body-mic .035 --treble 1.29)
check_voicing(warm --hardness .54 --coupling .99 --decay 1.23 --touch 2.25
              --body-mic .51 --treble .48)


# Recording presets also honor explicit options on either side.
set(common note 44 90 .16)
set(flags --rate 48000 --gain .15 --threads 1 --partials 32 --tail 0)
execute_process(COMMAND "${PIANO}" ${common} "array-manual.wav" ${flags}
    --hardness 1.91 --touch 2.18 --coupling .99 --decay 1.30 --unison 1.02
    --mechanics 1.08 --far-mix .25 --body-mic .10 --room .76 --room-time 1.93 --treble .96 --damper-time .056
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${PIANO}" ${common} "array-preset.wav" ${flags}
    --far-mix .25 --preset concert --treble .96 COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "array-manual.wav" manual)
file(SHA256 "array-preset.wav" preset)
if(NOT manual STREQUAL preset)
    message(FATAL_ERROR "Microphone preset ignored explicit settings")
endif()
execute_process(COMMAND "${PIANO}" presets OUTPUT_VARIABLE list COMMAND_ERROR_IS_FATAL ANY)
foreach(name IN ITEMS studio stage concert chamber velvet gallery)
    if(NOT list MATCHES "${name} [|]")
        message(FATAL_ERROR "Missing preset ${name}")
    endif()
endforeach()
execute_process(COMMAND "${PIANO}" inspect 60 60 --preset unknown RESULT_VARIABLE result)
if(result EQUAL 0)
    message(FATAL_ERROR "Invalid preset accepted")
endif()
