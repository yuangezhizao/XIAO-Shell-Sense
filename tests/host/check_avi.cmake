function(check_avi path count seconds)
    execute_process(COMMAND ffprobe -v error -select_streams v:0 -count_frames
        -show_entries stream=codec_name,width,height,duration,nb_read_frames
        -of default=noprint_wrappers=1 "${path}"
        RESULT_VARIABLE rc OUTPUT_VARIABLE info ERROR_VARIABLE errors)
    message(STATUS "${path}:\n${info}")
    if(NOT rc EQUAL 0 OR errors OR NOT info MATCHES "codec_name=mjpeg\n"
       OR NOT info MATCHES "width=64\n" OR NOT info MATCHES "height=48\n"
       OR NOT info MATCHES "nb_read_frames=${count}\n"
       OR NOT info MATCHES "duration=${seconds}\n")
        message(FATAL_ERROR "${path} 探测失败: ${errors}")
    endif()
    execute_process(COMMAND ffmpeg -v error -i "${path}" -f null -
        RESULT_VARIABLE rc ERROR_VARIABLE errors)
    if(NOT rc EQUAL 0 OR errors)
        message(FATAL_ERROR "${path} 解码失败: ${errors}")
    endif()
endfunction()

check_avi(normal.avi 5 1.234000)
check_avi(saved.avi 1 0.200000)
check_avi(limit.avi 256 30.000000)
