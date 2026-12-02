# AirPlay 1(RAOP) 수신기(계획 6). 순수 C(rtsp_msg, raop_*)는 PC 테스트,
# *_esp.c는 소켓·PSA 암호·ALAC 해독(esp_audio_codec)·mDNS.
idf_component_register(
    SRCS "rtsp_msg.c" "raop_b64.c" "raop_sdp.c" "raop_rtp.c" "raop_jitter.c" "raop_pcm.c" "raop_session.c"
         "raop_crypto_esp.c" "alac_dec_esp.c" "airplay_esp.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES audio mbedtls esp_wifi esp_timer lwip freertos
)
