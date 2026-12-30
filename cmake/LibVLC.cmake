# Fetches the official, unmodified libVLC build and copies only the plugins listed below.
#
# The package also contains plugins under the GPL (x264, lua, rtp, ...). They must not be
# shipped with this project, hence an allowlist. tests/tst_vlcplugins.cpp guards it.
include(FetchContent)

set(LIBVLC_VERSION 3.0.24)
FetchContent_Declare(libvlc
    URL "https://api.nuget.org/v3-flatcontainer/videolan.libvlc.windows/${LIBVLC_VERSION}/videolan.libvlc.windows.${LIBVLC_VERSION}.nupkg"
    URL_HASH SHA256=3da3f37ee2b2b10e5c788d830a3b513658c36521ea1b0f966ed86eb69f41ef3c
    DOWNLOAD_NAME libvlc.zip
)
FetchContent_MakeAvailable(libvlc)
set(LIBVLC_DIR "${libvlc_SOURCE_DIR}/build/x64")

add_library(LibVLC::LibVLC SHARED IMPORTED GLOBAL)
set_target_properties(LibVLC::LibVLC PROPERTIES
    IMPORTED_LOCATION "${LIBVLC_DIR}/libvlc.dll"
    IMPORTED_IMPLIB "${LIBVLC_DIR}/libvlc.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${LIBVLC_DIR}/include"
)

set(LIBVLC_PLUGINS
    # RTSP/RTP input
    access/liblive555
    demux/libmjpeg
    demux/libps
    demux/libts
    keystore/libmemory_keystore
    # Decoding, including hardware decoding. The Direct3D 11 plugins are left out on purpose:
    # with 16 tiles they need about three times the processor time of Direct3D 9 and drop
    # pictures. Without them libVLC picks Direct3D 9.
    codec/libadpcm
    codec/libavcodec
    codec/libdxva2
    codec/libg711
    codec/liblpcm
    codec/librawvideo
    packetizer/libpacketizer_copy
    packetizer/libpacketizer_h264
    packetizer/libpacketizer_hevc
    packetizer/libpacketizer_mpeg4audio
    packetizer/libpacketizer_mpeg4video
    packetizer/libpacketizer_mpegaudio
    # Saving recordings as a file
    access/libfilesystem
    access_output/libaccess_output_file
    mux/libmux_mp4
    stream_out/libstream_out_standard
    stream_out/libstream_out_transcode
    # Video output
    d3d9/libdirect3d9_filters
    video_chroma/libchain
    video_chroma/libi420_10_p010
    video_chroma/libi420_nv12
    video_chroma/libi420_rgb
    video_chroma/libi420_rgb_sse2
    video_chroma/libi420_yuy2
    video_chroma/libi420_yuy2_sse2
    video_chroma/libswscale
    video_filter/libdeinterlace
    video_filter/libscale
    video_output/libdirect3d9
    video_output/libdrawable
    video_output/libvmem
    video_output/libwingdi
    # Audio output
    audio_filter/libaudio_format
    audio_filter/libsimple_channel_mixer
    audio_filter/libtrivial_channel_mixer
    audio_filter/libugly_resampler
    audio_mixer/libfloat_mixer
    audio_mixer/libinteger_mixer
    audio_output/libdirectsound
    audio_output/libmmdevice
    audio_output/libwasapi
)

set(runtime_files libvlc.dll libvlccore.dll)
foreach(plugin IN LISTS LIBVLC_PLUGINS)
    list(APPEND runtime_files "plugins/${plugin}_plugin.dll")
endforeach()

# Plugins taken off the list must not stay behind from an earlier build.
file(GLOB_RECURSE present_plugins RELATIVE "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/plugins/*_plugin.dll")
foreach(file IN LISTS present_plugins)
    if(NOT file IN_LIST runtime_files)
        file(REMOVE "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${file}")
    endif()
endforeach()

set(copied_files)
foreach(file IN LISTS runtime_files)
    if(NOT EXISTS "${LIBVLC_DIR}/${file}")
        message(FATAL_ERROR "Nicht im libVLC-Paket enthalten: ${file}")
    endif()
    set(target_file "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${file}")
    add_custom_command(OUTPUT "${target_file}"
        COMMAND "${CMAKE_COMMAND}" -E copy "${LIBVLC_DIR}/${file}" "${target_file}"
        DEPENDS "${LIBVLC_DIR}/${file}"
        VERBATIM
    )
    list(APPEND copied_files "${target_file}")
endforeach()
add_custom_target(libvlc_runtime DEPENDS ${copied_files})
