# 치이카와치 — 계획 6: AirPlay 스피커 모드 구현 계획

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.
>
> **실행 방식:** 코드·테스트는 Claude가 쓴다. 사용자는 집에서 아이폰으로 실기 확인을 한다(Task 9).
>
> **표기:** **[실물 확인]** 실기에서 확인 후 고친다. **[빌드 확인]** 처음 빌드할 때 ESP-IDF v6.1·컴포넌트 버전에서 이름을 확인한다. **[제안]** Claude가 정한 것으로 바꿀 수 있다.

**Goal:** 아이폰 제어 센터에서 "치이카와치 (usagi)"를 골라 음악을 틀면 시계 스피커로 나온다(AirPlay 1). 알람이 시작되면 AirPlay는 끊긴다.

**Architecture:** 새 컴포넌트 `components/airplay/`를 만든다. 프로토콜 처리(RTSP 파싱, SDP, RTP, 지터 버퍼, 세션 상태, PCM 처리)는 순수 C로 PC에서 테스트한다. 소켓·mbedtls·ALAC 해독·mDNS는 `*_esp.c`에 둔다. 오디오 작업에는 가장 낮은 우선순위의 "스트림" 소스를 더한다. 오디오 작업이 스트림에서 샘플을 끌어가고, 다른 소리 명령이 오면 스트림을 끊고 AirPlay에 알린다.

**Tech Stack:** ESP-IDF v6.1, lwIP 소켓(TCP·UDP), mbedtls(RSA·AES), `espressif/mdns`, `espressif/esp_audio_codec`(ALAC 해독), Unity·gcovr·cppcheck

**Spec:** `docs/specs/2026-12-02-airplay-design.md` (상위: `docs/specs/2026-11-16-usagi-alarm-clock-design.md`)

> **실행 메모 (2026-12-02, Task 1~8 코드 작성)**
> - PC 테스트 27개 파일 통과, 순수 C 라인 커버리지 97.3%, cppcheck 경고 0.
> - 계획과 달라진 점
>   - **암호는 PSA Crypto로 썼다.** ESP-IDF 6.1은 mbedtls 4(`CONFIG_MBEDTLS_VER_4_X_SUPPORT`)라 `mbedtls_rsa_*`·`mbedtls_aes_*`가 공개 API에 없다. 서명은 `PSA_ALG_RSA_PKCS1V15_SIGN_RAW`, 키 풀기는 `PSA_ALG_RSA_OAEP(PSA_ALG_SHA_1)`, 패킷은 `PSA_ALG_CBC_NO_PADDING`이다. 키는 용도별로 두 번 넣는다. AES 키는 `raop_crypto_set_aes_key`로 세션마다 한 번 넣고, `raop_crypto_decrypt_packet(iv, buf, len)`로 푼다.
>   - **설정 호환:** `airplay_disabled`(uint8)는 예전 구조체 끝 패딩 자리(오프셋 71, 크기 72 그대로)에 들어간다. 그래서 길이로 예전 값을 구분할 수 없다. 대신 이 바이트가 0·1이 아니면 켜짐으로 읽는다.
>   - UDP 소켓 3개는 부팅 때 한 번 열어 두고(6000~6002), 세션이 없을 때 온 패킷은 버린다.
>   - TCP·UDP는 IPv6 소켓을 `[::]`에 묶어 IPv4 접속도 받는다(매핑 주소). `Apple-Response`에 쓰는 주소는 받은 소켓의 로컬 주소다.
>   - 소켓 수: `CONFIG_LWIP_MAX_SOCKETS=16`(웹 서버 9 + DNS 1 + AirPlay 5).
>   - 웹 스위치는 `#tab-settings input`의 `min-height: 40px`에 밀리지 않게 id 선택자로 크기를 고정했다.
>   - 화면은 상태 줄에 `"AirPlay  " + Wi-Fi 표시`로 보인다.
>   - AirPort 키는 shairport-sync `common.c`에서 꺼내 `components/airplay/include/airport_key.h`로 넣었다(openssl `rsa -check` 통과, 2048비트).
>   - `esp_audio_codec`(2.6.2)를 더하자 의존성이 다시 풀리면서 LVGL이 9.6으로 올라가 설정 경고(-Werror)로 빌드가 멈췄다. `display_ui`에서 `lvgl/lvgl: "~9.5.0"`로 고정했다.
>   - AirPlay 큰 버퍼는 `EXT_RAM_BSS_ATTR`로 PSRAM에 둔다(`CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y`). 내부 RAM 사용 19KB → 0.8KB.
>   - Docker 빌드 폴더는 `build-docker/`(`idf.py -B build-docker build`). 펌웨어 1.82MB(OTA 슬롯의 43%), 경고 0.
> - **전체 검토 반영 (2026-12-02):** 큰 문제 없음(알람을 늦추는 경로 없음). 지적 5개를 고쳤다.
>   1. 엉뚱한 RTP 패킷이 지터 버퍼 시작점이 되면 몇 분간 무음 → UDP는 RTSP 상대 IP에서 온 것만 받고, RECORD·FLUSH의 `RTP-Info: seq=`를 시작점으로(`raop_jitter_anchor`), 재생 전 늦은 패킷이 64개 연달아 오면 다시 잡는다.
>   2. ANNOUNCE 뒤 알람 회차가 시작되면 SETUP·RECORD도 453.
>   3. ALAC 해독 실패 경고를 처음과 500번마다만(우선순위 10 작업의 로그 홍수 방지).
>   4. 마지막 패킷 시각을 32비트 ms 틱으로(64비트 값이 작업 사이에서 찢어지지 않게).
>   5. RTSP 연결에 TCP keepalive(30초 뒤 5초 간격 6번): 아이폰이 사라지면 1분 안에 끊긴다.
> - 남은 것: Task 9 실기(집, 아이폰). 특히 ALAC 쿠키 형식, mDNS 목록 노출, PSA 서명이 아이폰에 받아들여지는지.

## Global Constraints

- 순수 C 파일은 ESP-IDF 헤더를 쓰지 않는다. ESP-IDF를 쓰는 파일은 이름이 `_esp.c`로 끝난다. PC 빌드는 `components/*/*.c` 중 `_esp.c`가 아닌 것을 모두 `-Wall -Wextra -Wpedantic -Werror`로 빌드한다.
- 오디오 출력은 44,100Hz 16비트 모노다. 스테레오는 `(L+R)/2`로 합친다.
- 볼륨 변환: dB ≤ -30 또는 -144 → 0, 그 밖에는 `round((dB+30)/30*100)`. 첫 값이 오기 전에는 50.
- 지터 버퍼: 칸 512개 × 1,536바이트, PSRAM에 시작할 때 한 번만 잡는다. 재생 시작은 250패킷(2.0초)이 쌓였을 때. 시계 오차 보정 기준은 목표 88,200프레임 ±11,025프레임이고, 1,152프레임마다 한 번 판단한다.
- mDNS: `_raop._tcp`, 포트 5000, 인스턴스 이름 `<MAC 12자리 대문자 hex>@치이카와치 (<클립 세트>)`, TXT는 설계 4.1의 목록 그대로(`cn=1`, `et=0,1`, `md` 없음).
- RTP 종류 판단은 항상 둘째 바이트 `& 0x7F`로 한다.
- 소리 패킷이 10초 넘게 안 오면 "쉬는 중": Wi-Fi 절전을 되돌리고 `airplay_active()`는 false. 다음 패킷에서 다시 켠다.
- 알람 회차 중 ANNOUNCE는 `453`, AirPlay가 꺼져 있으면 `403`, 지원하지 않는 형식은 `415`, 잘못된 요청은 `400`, 순서가 틀린 요청은 `455`, 모르는 메서드는 `501`로 답한다.
- 커밋 메시지 끝에 `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. 커밋·푸시는 사용자가 요청할 때만 한다.

## Review Focus

1. **알람 중 스트림 시작 요청:** 본 알람 노래가 울리는 중에 `AUDIO_OP_STREAM`이 오면 노래를 다시 열지 않고 그대로 두고, AirPlay에는 거절(끊김)을 알린다 → Task 6 `test_stream_refused_while_alarm_song`.
2. **순서 번호 한 바퀴(65535→0):** 지터 버퍼가 넘어가는 지점에서 늦은 패킷이나 빈 번호로 잘못 보지 않는다 → Task 3 `test_jitter_wraparound`.
3. **업데이트 전 설정 blob:** 예전 설정도 읽히고 AirPlay는 켜짐이다 → Task 7 `test_settings_old_padding_reads_airplay_on`.
4. **요청이 TCP로 쪼개져 오거나 두 개가 붙어 올 때:** 덜 온 요청은 0을 돌려주고, 붙어 온 요청은 하나씩 소비한다 → Task 1 `test_parse_partial_then_complete`, `test_parse_two_pipelined`.
5. **base64에 `=`가 없거나 줄바꿈이 낀 키:** 아이폰의 `rsaaeskey`·`aesiv`는 패딩 없이 온다 → Task 1 `test_b64_decode_unpadded`, `test_b64_decode_skips_whitespace`.

---

## File Structure

| 파일 | 책임 |
|---|---|
| Create `components/airplay/CMakeLists.txt`, `idf_component.yml` | 컴포넌트 등록, `espressif/esp_audio_codec` 의존 |
| Create `components/airplay/include/rtsp_msg.h`, `rtsp_msg.c` | RTSP 요청 파싱, 응답 만들기 |
| Create `components/airplay/include/raop_b64.h`, `raop_b64.c` | base64 |
| Create `components/airplay/include/raop_sdp.h`, `raop_sdp.c` | SDP 해석, ALAC 쿠키 |
| Create `components/airplay/include/raop_rtp.h`, `raop_rtp.c` | RTP 패킷 구분, 재전송 요청 |
| Create `components/airplay/include/raop_jitter.h`, `raop_jitter.c` | 순서 번호 버퍼 |
| Create `components/airplay/include/raop_pcm.h`, `raop_pcm.c` | 모노 합치기, 볼륨 변환, 오차 보정 |
| Create `components/airplay/include/raop_session.h`, `raop_session.c` | RTSP 요청 → 응답·할 일 |
| Create `components/airplay/raop_crypto_esp.c` (헤더 `include/raop_crypto_esp.h`) | RSA 서명·OAEP, AES-CBC |
| Create `components/airplay/alac_dec_esp.c` (헤더 `include/alac_dec_esp.h`) | ALAC 해독 감싸기 |
| Create `components/airplay/airplay_esp.c`, `include/airplay.h` | TCP·UDP 작업, mDNS, Wi-Fi 절전, 오디오 연결, 공개 API |
| Modify `components/audio/include/audio.h`, `audio_player.h`, `audio_player.c`, `audio_esp.c` | 스트림 소스 |
| Modify `components/app_config/include/app_config.h`, `app_config.c`, `store_codec.c` | `airplay_disabled` 설정 |
| Modify `components/web_api/web_json.c`, `web/index.html`, `web/app.js`, `tools/web_preview.mjs` | 설정 API·화면 |
| Modify `components/display_ui/include/display_ui.h`, `display_ui_esp.c`, `main/main.c` | "AirPlay" 표시, 연결 |
| Tests `test/host/test_rtsp_msg.c`, `test_raop_b64.c`, `test_raop_sdp.c`, `test_raop_rtp.c`, `test_raop_jitter.c`, `test_raop_pcm.c`, `test_raop_session.c` (새로), `test_audio_player.c`, `test_store_codec.c`, `test_app_config.c`, `test_web_json.c` (수정) | |

PC 테스트 빌드(`test/host/CMakeLists.txt`)는 글롭이라 고칠 필요가 없다. 새 `test_*.c`는 자동으로 ctest 항목이 된다.

---

### Task 1: RTSP 메시지와 base64

**Files:**
- Create: `components/airplay/include/rtsp_msg.h`, `components/airplay/rtsp_msg.c`, `components/airplay/include/raop_b64.h`, `components/airplay/raop_b64.c`
- Create: `components/airplay/CMakeLists.txt` (이 Task에서는 순수 C 파일 두 개만 SRCS에 넣는다. 다음 Task마다 더한다)
- Test: `test/host/test_rtsp_msg.c`, `test/host/test_raop_b64.c`

**Interfaces:**
- Produces:
  ```c
  #define RTSP_MAX_HEADERS 24
  typedef struct { const char *name; size_t name_len; const char *value; size_t value_len; } rtsp_header_t;
  typedef struct {
      char method[16]; char uri[128]; int cseq;          /* CSeq 없으면 -1 */
      size_t n_headers; rtsp_header_t headers[RTSP_MAX_HEADERS];
      const char *body; size_t body_len;                  /* Content-Length 없으면 0 */
  } rtsp_req_t;
  /* buf에 완전한 요청이 하나 있으면 소비한 바이트 수(>0), 덜 왔으면 0, 형식 오류면 -1. 포인터는 buf 안을 가리킨다 */
  int rtsp_parse(const char *buf, size_t len, rtsp_req_t *out);
  /* 이름은 대소문자 무시. 없으면 NULL */
  const char *rtsp_header(const rtsp_req_t *r, const char *name, size_t *value_len);
  /* "RTSP/1.0 <code> <이유>\r\nCSeq: <n>\r\nServer: Chiikawatch/1.0\r\n<extra>Content-Length: <len>\r\n\r\n<body>".
     extra는 "\r\n"으로 끝나는 헤더 줄들(NULL 가능). Content-Length 줄은 body_len > 0일 때만. 넘치면 0 */
  size_t rtsp_build_response(char *out, size_t cap, int code, int cseq, const char *extra, const char *body, size_t body_len);
  const char *rtsp_reason(int code);   /* 200 "OK", 400 "Bad Request", 403 "Forbidden", 415 "Unsupported Media Type", 453 "Not Enough Bandwidth", 455 "Method Not Valid in This State", 501 "Not Implemented" */

  /* 패딩 없음·공백/줄바꿈 섞임 허용. 잘못된 글자나 cap 부족이면 0 */
  size_t raop_b64_decode(const char *in, size_t in_len, uint8_t *out, size_t cap);
  /* pad=false면 '='를 붙이지 않는다. 끝 0 포함 cap 부족이면 0 */
  size_t raop_b64_encode(const uint8_t *in, size_t n, char *out, size_t cap, bool pad);
  ```

- [ ] **Step 1: 실패하는 테스트 작성**

  `test_rtsp_msg.c`:
  - `test_parse_options_with_challenge`: `"OPTIONS * RTSP/1.0\r\nCSeq: 1\r\nApple-Challenge: QUJDREVGR0hJSktMTU5PUA\r\n\r\n"` → 반환값 = 전체 길이, `method`="OPTIONS", `uri`="*", `cseq`=1, `rtsp_header(&r,"apple-challenge",&n)`이 `"QUJDREVGR0hJSktMTU5PUA"`, `body_len`=0
  - `test_parse_announce_body`: Content-Length: 5와 본문 `"v=0\r\n"` → `body_len`=5, 반환값에 본문 포함
  - `test_parse_partial_then_complete`: 머리만 온 버퍼 → 0, 본문이 덜 온 버퍼 → 0, 모두 온 버퍼 → 전체 길이
  - `test_parse_two_pipelined`: 요청 두 개를 붙인 버퍼 → 첫 반환값이 첫 요청 길이, 그 뒤 버퍼로 다시 부르면 둘째 요청
  - `test_parse_garbage_is_error`: `"HELLO\r\n\r\n"` → -1
  - `test_build_response_with_body`: `rtsp_build_response(out, sizeof out, 200, 7, "Public: A\r\n", "volume: 0\r\n", 11)`이 `"RTSP/1.0 200 OK\r\nCSeq: 7\r\nServer: Chiikawatch/1.0\r\nPublic: A\r\nContent-Length: 11\r\n\r\nvolume: 0\r\n"`와 같다
  - `test_build_response_too_small`: cap 10 → 0

  `test_raop_b64.c`:
  - `test_b64_roundtrip_padded`: `"hello"` ↔ `"aGVsbG8="`
  - `test_b64_decode_unpadded`: `"aGVsbG8"` → `"hello"`(5)
  - `test_b64_decode_skips_whitespace`: `"aGVs\r\nbG8="` → `"hello"`
  - `test_b64_encode_no_pad`: 16바이트 `0x00..0x0f`, pad=false → 끝에 `=` 없음, 22자
  - `test_b64_decode_bad_char`: `"aGV*bG8="` → 0

- [ ] **Step 2: 실패 확인** — `bash tools/run_host_tests.sh` → 두 테스트가 링크 오류로 실패
- [ ] **Step 3: 구현** — 위 시그니처대로 `rtsp_msg.c`, `raop_b64.c`. 헤더 줄 끝은 `\r\n`만 인정한다. `Content-Length`가 숫자가 아니면 -1.
- [ ] **Step 4: 통과 확인** — `bash tools/run_host_tests.sh` → 모두 통과, 경고 0
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(airplay): RTSP 메시지 파싱과 base64`

---

### Task 2: SDP와 ALAC 쿠키

**Files:**
- Create: `components/airplay/include/raop_sdp.h`, `components/airplay/raop_sdp.c`
- Test: `test/host/test_raop_sdp.c`

**Interfaces:**
- Consumes: `raop_b64_decode` (Task 1)
- Produces:
  ```c
  #define RAOP_FMTP_N 11   /* frameLength compat bitDepth pb mb kb numChannels maxRun maxFrameBytes avgBitRate sampleRate */
  typedef struct {
      uint32_t fmtp[RAOP_FMTP_N];
      bool     encrypted;               /* rsaaeskey가 있으면 true */
      uint8_t  aes_key_enc[512]; size_t aes_key_enc_len;
      uint8_t  aes_iv[16];
  } raop_sdp_t;
  typedef enum { RAOP_SDP_OK = 0, RAOP_SDP_BAD, RAOP_SDP_UNSUPPORTED } raop_sdp_result_t;
  raop_sdp_result_t raop_sdp_parse(const char *body, size_t len, raop_sdp_t *out);
  void raop_alac_cookie(const uint32_t fmtp[RAOP_FMTP_N], uint8_t out[24]);   /* ALACSpecificConfig, 빅 엔디언 */
  ```

- [ ] **Step 1: 실패하는 테스트 작성** — 픽스처는 아이폰이 보내는 형태의 SDP 문자열(줄 끝 `\r\n`):
  `v=0`, `o=iTunes 3413821438 0 IN IP4 192.168.1.5`, `s=iTunes`, `c=IN IP4 192.168.1.5`, `t=0 0`, `m=audio 0 RTP/AVP 96`, `a=rtpmap:96 AppleLossless`, `a=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100`, `a=rsaaeskey:<256바이트를 base64로, 패딩 없이>`, `a=aesiv:<16바이트를 base64로, 패딩 없이>`
  - `test_sdp_parse_iphone`: OK, `fmtp` = {352,0,16,40,10,14,2,255,0,0,44100}, `encrypted`, `aes_key_enc_len`=256, `aes_iv`가 원래 16바이트와 같다
  - `test_sdp_unencrypted`: rsaaeskey·aesiv 줄이 없으면 OK, `encrypted`=false
  - `test_sdp_rejects_pcm`: `a=rtpmap:96 L16/44100/2` → UNSUPPORTED
  - `test_sdp_rejects_48k`: fmtp 마지막이 48000 → UNSUPPORTED (352·16·2·44100이 아니면 모두 UNSUPPORTED)
  - `test_sdp_missing_fmtp`: fmtp 줄 없음 → BAD
  - `test_sdp_iv_wrong_length`: aesiv가 15바이트 → BAD
  - `test_alac_cookie_bytes`: 위 fmtp → `00 00 01 60 00 10 28 0a 0e 02 00 ff 00 00 00 00 00 00 00 00 00 00 ac 44`
- [ ] **Step 2: 실패 확인** — `bash tools/run_host_tests.sh`
- [ ] **Step 3: 구현** — `raop_sdp_parse`, `raop_alac_cookie`. 줄 끝은 `\r\n`이나 `\n` 둘 다 받는다.
- [ ] **Step 4: 통과 확인**
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(airplay): ANNOUNCE SDP 해석과 ALAC 쿠키`

---

### Task 3: RTP 패킷과 지터 버퍼

**Files:**
- Create: `components/airplay/include/raop_rtp.h`, `raop_rtp.c`, `include/raop_jitter.h`, `raop_jitter.c`
- Test: `test/host/test_raop_rtp.c`, `test/host/test_raop_jitter.c`

**Interfaces:**
- Produces:
  ```c
  typedef enum { RTP_AUDIO = 0, RTP_RESENT_AUDIO, RTP_SYNC, RTP_OTHER, RTP_BAD } rtp_kind_t;
  typedef struct { rtp_kind_t kind; uint16_t seq; uint32_t timestamp; const uint8_t *payload; size_t payload_len; } rtp_pkt_t;
  /* (byte1 & 0x7f): 0x60 소리, 0x56 재전송(앞 4바이트를 떼고 소리로 읽음, kind=RTP_RESENT_AUDIO), 0x54 동기화, 그 밖 OTHER. 12바이트 미만 BAD */
  rtp_kind_t raop_rtp_parse(const uint8_t *buf, size_t len, rtp_pkt_t *out);
  /* 0x80 0xD5 req_seq(BE16) first(BE16) count(BE16). 항상 8 */
  size_t raop_rtp_resend_req(uint8_t out[8], uint16_t req_seq, uint16_t first, uint16_t count);

  #define RAOP_JIT_SLOTS      512
  #define RAOP_JIT_SLOT_BYTES 1536
  #define RAOP_START_PACKETS  250
  typedef struct {
      uint8_t *mem;                         /* SLOTS × SLOT_BYTES, 호출자가 잡아 준다 */
      uint16_t len[RAOP_JIT_SLOTS];
      bool     full[RAOP_JIT_SLOTS];
      bool     anchored;                    /* 첫 패킷을 받아 head가 정해졌는지 */
      uint16_t head;                        /* 다음에 꺼낼 번호 */
      uint16_t top;                         /* 받은 가장 큰 번호 + 1 */
  } raop_jitter_t;
  typedef enum { JIT_STORED = 0, JIT_LATE, JIT_DUP, JIT_RESET, JIT_TOO_BIG } jit_put_t;
  typedef enum { JIT_GOT = 0, JIT_MISSING, JIT_EMPTY } jit_get_t;
  void      raop_jitter_init(raop_jitter_t *j, uint8_t *mem);
  /* 새로 빈 번호가 생기면 *gap_count > 0 (첫 번호 *gap_first). 앞선 거리가 SLOTS 이상이면 비우고 그 번호부터(JIT_RESET) */
  jit_put_t raop_jitter_put(raop_jitter_t *j, uint16_t seq, const uint8_t *data, size_t len, uint16_t *gap_first, uint16_t *gap_count);
  /* head를 하나 꺼내 head를 1 늘린다. 빈 칸이면 JIT_MISSING(그래도 head는 늘어남), head==top이면 JIT_EMPTY */
  jit_get_t raop_jitter_get(raop_jitter_t *j, uint8_t *out, size_t cap, size_t *len);
  uint16_t  raop_jitter_span(const raop_jitter_t *j);   /* top - head (빈 칸 포함) */
  void      raop_jitter_flush(raop_jitter_t *j);        /* 모두 비우고 anchored=false */
  ```
  번호 비교는 `(int16_t)(a - b)`로 한다.

- [ ] **Step 1: 실패하는 테스트 작성**
  - `test_rtp_audio`: `80 60 00 05 00 00 01 60 ...`(12바이트 머리 + 본문 20) → AUDIO, seq 5, ts 352, payload_len 20
  - `test_rtp_marker_bit_ignored`: 둘째 바이트 `0xE0` → AUDIO
  - `test_rtp_resent`: `80 D6 00 01` + 위 패킷 → RESENT_AUDIO, seq 5
  - `test_rtp_sync_and_short`: `0x54` → SYNC, 8바이트 → BAD
  - `test_resend_req_bytes`: `(1, 100, 3)` → `80 D5 00 01 00 64 00 03`
  - `test_jitter_in_order`: 10, 11, 12 넣기 → span 3, 꺼내면 같은 데이터·순서, 이어서 EMPTY
  - `test_jitter_reorder_and_gap`: 10, 13 → 13을 넣을 때 gap (11, 2), get 순서 GOT, MISSING, MISSING, GOT. 11이 뒤늦게 오면 STORED이고 그 자리에서 GOT
  - `test_jitter_late_and_dup`: 10 꺼낸 뒤 10 → LATE, 11 두 번 → 두 번째 DUP
  - `test_jitter_wraparound`: 65534, 65535, 0, 1 → 빈 번호 없음, 꺼내는 순서 그대로, span 4
  - `test_jitter_far_ahead_resets`: head 10에서 10+512 → RESET, 그 뒤 span 1
  - `test_jitter_too_big`: 1,537바이트 → TOO_BIG
  - `test_jitter_flush`: flush 뒤 첫 패킷 500 → head 500
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현**
- [ ] **Step 4: 통과 확인**
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(airplay): RTP 패킷 구분과 지터 버퍼`

---

### Task 4: PCM 처리 (모노, 볼륨, 오차 보정)

**Files:**
- Create: `components/airplay/include/raop_pcm.h`, `raop_pcm.c`
- Test: `test/host/test_raop_pcm.c`

**Interfaces:**
- Produces:
  ```c
  #define RAOP_TARGET_FRAMES 88200
  #define RAOP_DRIFT_BAND    11025
  #define RAOP_DRIFT_BLOCK   1152
  void    raop_pcm_to_mono(const int16_t *stereo, size_t frames, int16_t *mono);   /* (L+R)>>1, 제자리(mono==stereo) 허용 */
  uint8_t raop_volume_from_db(float db);
  /* 버퍼에 쌓인 프레임 수를 보고 이번 블록에서 -1(1프레임 버림), +1(1프레임 한 번 더), 0 */
  int     raop_drift_adjust(int32_t fill_frames);
  ```
- [ ] **Step 1: 실패하는 테스트 작성**
  - `test_mono_mix`: (1000, 3000) → 2000, (32767, 32767) → 32767, (-32768, -32768) → -32768, (1, 0) → 0
  - `test_mono_in_place`
  - `test_volume_db`: -144 → 0, -30 → 0, -31 → 0, -15 → 50, 0 → 100, -0.1 → 100, +3 → 100
  - `test_drift`: 88200 → 0, 88200+11025 → 0, 88200+11026 → -1, 88200-11026 → +1
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현**
- [ ] **Step 4: 통과 확인**
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(airplay): 모노 합치기, 볼륨 변환, 시계 오차 보정`

---

### Task 5: 세션 (RTSP 요청 → 응답과 할 일)

**Files:**
- Create: `components/airplay/include/raop_session.h`, `raop_session.c`
- Test: `test/host/test_raop_session.c`

**Interfaces:**
- Consumes: `rtsp_req_t`, `rtsp_header`, `rtsp_build_response` (Task 1), `raop_b64_*` (Task 1), `raop_sdp_parse`, `raop_alac_cookie` (Task 2), `raop_volume_from_db` (Task 4)
- Produces:
  ```c
  typedef struct {
      /* msg(len ≤ 38)를 PKCS#1 v1.5로 서명(해시 없음). 서명 길이, 실패 0 */
      size_t (*sign)(void *ctx, const uint8_t *msg, size_t len, uint8_t *out, size_t cap);
      /* rsaaeskey를 OAEP(SHA-1)로 풀어 16바이트. 실패 false */
      bool   (*decrypt_key)(void *ctx, const uint8_t *in, size_t len, uint8_t key[16]);
      void   *ctx;
  } raop_crypto_t;
  typedef struct {
      bool     enabled, alarm_busy;
      uint8_t  ip[16]; uint8_t ip_len;                      /* 이 연결의 내 주소: IPv4면 4, IPv6면 16 */
      uint8_t  mac[6];                                      /* Wi-Fi STA MAC */
      uint16_t server_port, control_port, timing_port;      /* 내가 연 UDP 포트 */
  } raop_env_t;
  typedef enum { RAOP_IDLE = 0, RAOP_ANNOUNCED, RAOP_READY, RAOP_PLAYING } raop_state_t;
  enum {
      RAOP_ACT_OPEN_UDP = 1 << 0,   /* SETUP: UDP 포트 열기(응답 전에 env의 포트가 정해져 있어야 함 → 아래 메모) */
      RAOP_ACT_START    = 1 << 1,   /* RECORD: 오디오에 STREAM */
      RAOP_ACT_FLUSH    = 1 << 2,
      RAOP_ACT_VOLUME   = 1 << 3,   /* s->volume 바뀜 */
      RAOP_ACT_END      = 1 << 4,   /* 세션 끝(UDP 닫기, 버퍼 비우기) */
      RAOP_ACT_CLOSE    = 1 << 5,   /* 응답을 보낸 뒤 TCP 닫기 */
  };
  typedef struct {
      raop_state_t state;
      bool     encrypted;
      uint8_t  key[16], iv[16], cookie[24];
      uint16_t client_control_port;
      uint8_t  volume;              /* 0..100, 처음 50 */
  } raop_session_t;
  void     raop_session_init(raop_session_t *s);
  /* 요청 하나 처리: 응답을 out에 쓰고(*out_len) 할 일 비트를 돌려준다 */
  uint32_t raop_session_handle(raop_session_t *s, const rtsp_req_t *req, const raop_env_t *env,
                               const raop_crypto_t *c, char *out, size_t cap, size_t *out_len);
  ```
  메모: UDP 포트는 연결을 받을 때 `airplay_esp.c`가 미리 열어서 env에 넣는다. 그래서 SETUP 응답에 바로 쓸 수 있다. `RAOP_ACT_OPEN_UDP`는 "이 포트로 받기 시작"이라는 뜻이다.

  메서드별 동작(설계 4.2):
  - OPTIONS → 200. `Public: ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER`. Apple-Challenge가 있으면 `Apple-Response`를 붙인다(챌린지 base64 풀기 → + 내 주소 `ip_len`바이트 + mac 6 → 32바이트보다 짧으면 32까지 0 채움 → sign → 패딩 없는 base64).
  - ANNOUNCE → 꺼짐 403, 알람 중 453, SDP BAD 400, UNSUPPORTED 415, 키 풀기 실패 400. `rsaaeskey`가 없으면 `encrypted=false`로 받는다. 성공하면 200, 상태 ANNOUNCED. PLAYING 중에 오면 `RAOP_ACT_END`를 같이 돌려주고 새 설정으로 바꾼다.
  - SETUP → ANNOUNCED가 아니면 455. `Transport`의 `control_port=` 숫자를 기억한다. 200 응답 헤더는 `Transport: RTP/AVP/UDP;unicast;mode=record;server_port=<>;control_port=<>;timing_port=<>`, `Session: 1`, `Audio-Jack-Status: connected; type=analog`. 상태 READY, `OPEN_UDP`.
  - RECORD → READY·PLAYING이 아니면 455. 200, `Audio-Latency: 88200`, 상태 PLAYING, `START`.
  - SET_PARAMETER → 본문에 `volume: <float>`가 있으면 볼륨을 바꾸고 `VOLUME`. 다른 본문(메타데이터·그림)은 무시하고 200.
  - GET_PARAMETER → 200 (본문 없음).
  - FLUSH → 200, `FLUSH`.
  - TEARDOWN → 200, `END | CLOSE`, 상태 IDLE.
  - 그 밖 → 501. CSeq가 없으면 400.

- [ ] **Step 1: 실패하는 테스트 작성** — 가짜 암호: `sign`은 받은 msg를 그대로 out에 복사해 길이를 돌려주고, `decrypt_key`는 in의 앞 16바이트를 키로 준다(`fail` 플래그가 서면 false).
  - `test_options_challenge_response`: 챌린지 16바이트 `"ABCDEFGHIJKLMNOP"`, ip 192.168.0.10(ip_len 4), mac 01..06 → `Apple-Response` 값을 b64로 풀면 32바이트이고 앞 16 = 챌린지, 이어서 C0 A8 00 0A, 01..06, 나머지 0. 응답에 `=` 없음
  - `test_options_challenge_ipv6`: ip_len 16 → 풀면 38바이트(채움 없음)
  - `test_announce_unencrypted`: rsaaeskey·aesiv 없는 SDP → 200, `encrypted`=false
  - `test_full_session_flow`: OPTIONS→ANNOUNCE→SETUP→RECORD→SET_PARAMETER(`volume: -15.000000`)→FLUSH→TEARDOWN, 각 단계의 코드 200과 비트(OPEN_UDP, START, VOLUME, FLUSH, END|CLOSE), 볼륨 50, 키·IV·쿠키가 SDP와 같음, SETUP 응답에 `server_port=6000;control_port=6001;timing_port=6002`, `client_control_port`가 요청의 값
  - `test_announce_while_alarm`: alarm_busy → 453, 상태 IDLE
  - `test_announce_disabled`: enabled=false → 403
  - `test_announce_unsupported`: 48k fmtp → 415
  - `test_announce_key_fail`: decrypt 실패 → 400
  - `test_setup_before_announce`: 455
  - `test_record_before_setup`: 455
  - `test_reannounce_while_playing`: PLAYING에서 ANNOUNCE → 200, 비트에 END, 상태 ANNOUNCED
  - `test_unknown_method`: `POST /fp-setup` → 501
  - `test_missing_cseq`: 400
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현**
- [ ] **Step 4: 통과 확인**
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(airplay): RAOP 세션 상태와 RTSP 응답`

---

### Task 6: 오디오에 스트림 소스 더하기

**Files:**
- Modify: `components/audio/include/audio.h`, `components/audio/include/audio_player.h`, `components/audio/audio_player.c`, `components/audio/audio_esp.c`
- Test: `test/host/test_audio_player.c`

**Interfaces:**
- Produces:
  ```c
  /* audio.h */
  AUDIO_OP_STREAM,   /* audio_op_t 끝에 추가: 등록된 스트림 소스 재생(가장 낮은 우선순위). volume 무시 */
  #ifdef ESP_PLATFORM
  typedef struct {
      /* 44.1kHz 모노를 최대 n샘플 채운다(볼륨은 소스가 적용). n보다 적게 주면 스트림이 끝난 것이다 */
      size_t (*read)(int16_t *out, size_t n);
      /* 다른 소리 명령에 밀려 끊겼거나 시작을 거절당함. 오디오 작업에서 불리니 빨리 돌아올 것 */
      void   (*preempted)(void);
  } audio_stream_src_t;
  void audio_set_stream_source(const audio_stream_src_t *src);
  #endif

  /* audio_player.h */
  PLAY_STREAM,       /* play_kind_t 끝에 추가 */
  /* 지금 재생이 NONE이나 STREAM일 때만 true (알람 소리 중에는 스트림을 시작하지 않는다) */
  bool audio_player_stream_allowed(const audio_player_t *p);
  ```
  `audio_player_on_cmd(STREAM)` → `PLAY_STREAM`. `audio_player_on_end`에서 `PLAY_STREAM` → `PLAY_NONE`.
  `audio_esp.c`:
  - `handle_cmd`: STREAM이 왔는데 `!audio_player_stream_allowed`면 `preempted()`만 부르고 지금 소리는 그대로 둔다. 지금이 `PLAY_STREAM`인데 STREAM이 아닌 명령이 오면, 새 동작을 시작하기 전에 `preempted()`를 부른다.
  - `start_action(PLAY_STREAM)` → `set_rate(44100)`.
  - `fill`의 STREAM 경로: 등록된 `read` 호출, 볼륨 적용 없음, `got < n`이면 ended.
- [ ] **Step 1: 실패하는 테스트 작성** (`test_audio_player.c`에 추가)
  - `test_stream_cmd_gives_stream`: 빈 상태에서 STREAM → PLAY_STREAM
  - `test_stream_allowed_only_when_idle_or_stream`: NONE·STREAM → true, SONG·BEEP_LOOP·CLIP·BEEP_TICK·CONFIRM·PREVIEW → false
  - `test_stream_refused_while_alarm_song`: ALARM_LOOP(SONG) 뒤 `audio_player_stream_allowed` false이고 `current.kind`는 SONG 그대로
  - `test_stream_end_goes_none`
  - `test_pre_tick_preempts_stream`: STREAM 뒤 PRE_TICK → CLIP 또는 BEEP_TICK
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현** (`audio_player.h`의 결정표 주석에 STREAM 두 줄을 더한다)
- [ ] **Step 4: 통과 확인** — PC 테스트 + `idf.py build`
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(audio): 가장 낮은 우선순위의 스트림 소스`

---

### Task 7: 설정 `airplay_disabled`, 웹 API·화면

**Files:**
- Modify: `components/app_config/include/app_config.h`, `app_config.c`, `store_codec.c`, `components/web_api/web_json.c`, `web/index.html`, `web/app.js`, `tools/web_preview.mjs`
- Test: `test/host/test_store_codec.c`, `test/host/test_app_config.c`, `test/host/test_web_json.c`

**Interfaces:**
- Produces:
  - `app_settings_t` 맨 끝에 `uint8_t airplay_disabled; /* 0 켜짐(기본), 1 꺼짐 */`
  - `app_settings_validate`: `airplay_disabled > 1`이면 false
  - `store_decode_settings`: payload 길이가 `sizeof(app_settings_t)`이거나 `offsetof(app_settings_t, airplay_disabled)`(예전 v2 길이)면 받는다. 예전 길이면 `airplay_disabled = 0`이다. STORE_VERSION은 올리지 않는다(알람 blob을 버리지 않으려고).
  - JSON: `"airplay": true|false` (true = 켜짐). GET에 늘 넣고, PUT에서는 선택 항목이다. 불이 아니면 400 `"airplay must be true or false"`.
  - 웹 설정 탭: "AirPlay 스피커" 켜기·끄기 줄과 설명 "같은 Wi-Fi의 아이폰에서 이 시계로 음악을 틀 수 있어요". 기존 설정 폼과 같은 방식으로 "설정 저장"에 함께 보낸다. 미리보기 서버 기본값은 `airplay: true`.
- [ ] **Step 1: 실패하는 테스트 작성**
  - `test_settings_roundtrip_airplay`: `airplay_disabled=1`로 인코드·디코드 → 1
  - `test_settings_v2_length_reads_airplay_on`: payload를 `offsetof(...)` 길이로 만든 blob(헤더 CRC 맞춤) → 디코드 성공, `airplay_disabled == 0`
  - `test_validate_airplay_flag`: 2 → false
  - `test_default_airplay_on`: `app_settings_default` → 0
  - `test_json_airplay_get_put`: GET에 `"airplay":true`, PUT `{"airplay":false}` → `airplay_disabled == 1`, PUT `{"airplay":"no"}` → 400
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현** — C, 웹 화면, 미리보기 서버
- [ ] **Step 4: 통과 확인** — PC 테스트. 화면은 `node tools/web_preview.mjs` + 375×812 미리보기에서 줄이 보이고, 저장하면 값이 유지된다.
- [ ] **Step 5: 커밋(사용자 요청 시)** — `feat(settings): AirPlay 켜기·끄기 설정`

---

### Task 8: ESP 쪽 — 암호, ALAC, 네트워크, 화면 표시, 연결

**Files:**
- Create: `components/airplay/raop_crypto_esp.c`, `include/raop_crypto_esp.h`, `alac_dec_esp.c`, `include/alac_dec_esp.h`, `airplay_esp.c`, `include/airplay.h`, `idf_component.yml`
- Modify: `components/airplay/CMakeLists.txt`(모든 파일, `PRIV_REQUIRES mbedtls esp_wifi esp_netif lwip audio app_config freertos esp_timer`, `REQUIRES` 헤더 의존), `components/display_ui/include/display_ui.h`, `display_ui_esp.c`, `main/main.c`, `main/CMakeLists.txt`(REQUIRES airplay)

**Interfaces:**
- Consumes: Task 1~7 전부, `audio_set_stream_source`, `audio_post(AUDIO_OP_STREAM)`, `audio_apply_volume`, `net_status()`
- Produces:
  ```c
  /* airplay.h */
  typedef struct { bool (*alarm_busy)(void); } airplay_hooks_t;
  esp_err_t airplay_start(const airplay_hooks_t *hooks);   /* net_start 뒤. 지터 메모리·작업·mDNS 광고 */
  void      airplay_set_enabled(bool on);                  /* 끄면 광고를 내리고, 재생 중이면 끊는다 */
  void      airplay_set_name(const char *nick);            /* "치이카와치 (<nick>)"로 인스턴스 이름을 바꾼다 */
  bool      airplay_active(void);                          /* RECORD 이후 세션이 살아 있으면 true */

  /* raop_crypto_esp.h */
  esp_err_t raop_crypto_init(void);                        /* 공지된 AirPort 키 PEM 파싱 */
  extern const raop_crypto_t raop_crypto;                  /* sign, decrypt_key */
  /* 16바이트 단위까지만 AES-128-CBC 풀기(제자리), 꼬리는 평문 그대로. IV는 매번 iv에서 다시 시작 */
  void      raop_crypto_decrypt_packet(const uint8_t key[16], const uint8_t iv[16], uint8_t *buf, size_t len);

  /* alac_dec_esp.h */
  esp_err_t alac_dec_open(const uint8_t cookie[24]);
  /* 352프레임 스테레오 int16을 out에. 프레임 수, 실패 0 */
  size_t    alac_dec_decode(const uint8_t *in, size_t len, int16_t *out, size_t out_frames);
  void      alac_dec_close(void);

  /* display_ui.h: ui_state_t 끝에 */
  bool airplay;   /* 상태 줄 Wi-Fi 표시 옆에 "AirPlay" */
  ```

- [ ] **Step 1: 의존성** — `components/airplay/idf_component.yml`에 `espressif/esp_audio_codec: "^2.4"`를 넣는다. **[빌드 확인]** `esp_alac_dec.h`의 `esp_alac_dec_cfg_t{codec_spec_info, spec_info_len}`, `esp_alac_dec_open/decode/close`, `esp_audio_dec_in_raw_t{buffer,len,consumed}`, `esp_audio_dec_out_frame_t{buffer,len,decoded_size}`가 받은 버전에 있는지 확인한다.
- [ ] **Step 2: `raop_crypto_esp.c`**
  - AirPort 개인키 PEM: shairport-sync 소스의 `super_secret_key`를 그대로 옮긴다. 출처를 주석으로 단다. 키 본문이 `MIIEpQIBAAKCAQEA59dE8qLieItsH1WgjrcFRKj6eUWqi+bGLOX1HL3U3GhC`로 시작하는지 확인한다.
  - 함수 구현: `mbedtls_pk_parse_key` → `mbedtls_rsa_*`. sign은 type 1 패딩을 직접 붙여 `mbedtls_rsa_private`로 만들고, decrypt는 `mbedtls_rsa_rsaes_oaep_decrypt`(SHA-1)를 쓴다. AES는 `mbedtls_aes_crypt_cbc`.
- [ ] **Step 3: `alac_dec_esp.c`**
  - 쿠키 24바이트로 열기를 먼저 해 본다.
  - 첫 decode가 실패하면 로그를 남긴다. **[실물 확인]** 설계 4.4의 대체 순서(`alac` 아톰 머리를 붙이기, Apple 해독기)는 Task 9에서 확인한 뒤에 정한다.
- [ ] **Step 4: `airplay_esp.c`**
  - 시작할 때:
    - 지터 메모리를 `heap_caps_malloc(RAOP_JIT_SLOTS*RAOP_JIT_SLOT_BYTES, MALLOC_CAP_SPIRAM)`로 한 번 잡는다.
    - 뮤텍스 하나를 만든다. 지터 버퍼 넣기·꺼내기를 이것으로 감싼다.
  - RTSP 작업(8KB, 우선순위 5):
    - TCP 5000에서 listen한다.
    - 연결을 받을 때마다 다음을 한다.
      - 이미 연결이 있으면 끊고 세션을 끝낸다.
      - UDP 3개(6000~6002, 실패하면 다음 번호)를 연다.
      - `getsockname`으로 내 IP를 env에 넣는다.
    - 4KB 버퍼로 받아 `rtsp_parse` 루프를 돌린다. 요청마다 `raop_session_handle` → 응답을 보내고, 돌려받은 비트를 처리한다.
      - START: `audio_post(STREAM)`, Wi-Fi 절전을 끄고 원래 값을 저장, active=true
      - FLUSH: 지터 버퍼 비우기, 재생 시작 전 상태로
      - END: UDP를 닫고, 버퍼를 비우고, 절전을 되돌리고, active=false
      - CLOSE: 소켓 닫기
    - `recv`는 200ms 타임아웃으로 받는다. 그 사이에 "밀려남" 플래그와 "꺼짐" 플래그를 확인해서 서 있으면 세션을 끝내고 연결을 닫는다.
    - 같은 주기로 마지막 소리 패킷 시각을 본다. 10초가 넘었으면 "쉬는 중"으로 바꾼다(절전 되돌림, active=false). UDP 작업이 소리 패킷을 받으면 "쉬는 중"을 풀고 절전을 다시 끈다.
  - UDP 작업(6KB, 우선순위 6): `select`로 소켓 3개를 기다린다.
    - 소리·재전송 패킷: 암호 풀기 → 지터 버퍼에 넣기. 빈 번호가 생기면 `raop_rtp_resend_req`를 아이폰의 제어 포트(IP는 TCP 상대 주소)로 보낸다.
    - 타이밍 포트로 온 것은 읽어서 버린다.
  - 스트림 소스 `read`(오디오 작업에서 불림):
    - 세션이 없으면 0을 돌려준다.
    - 재생 시작 전이면 무음을 준다. span ≥ `RAOP_START_PACKETS`가 되면 재생을 시작한다.
    - 재생 중에는 패킷을 꺼낸다(GOT → ALAC → 모노, MISSING → 352 무음, EMPTY → 무음을 주고 재생 시작 전 상태로).
    - 1,152샘플마다 `raop_drift_adjust(span*352)`를 적용한다.
    - 마지막에 `audio_apply_volume(s->volume)`를 적용하고 n을 돌려준다.
    - 다 쓰지 못한 모노 샘플은 다음 호출로 넘긴다.
  - `preempted`: "밀려남" 플래그만 세운다.
  - mDNS:
    - `mdns_service_add(instance, "_raop", "_tcp", 5000, txt, n)`. 이름을 바꿀 때는 `mdns_service_instance_name_set`, 끌 때는 `mdns_service_remove`를 쓴다.
    - MAC은 `esp_read_mac(..., ESP_MAC_WIFI_STA)`로 읽는다.
  - 10초마다 로그(span, 빠진 수, 재전송 요청 수)를 남긴다.
- [ ] **Step 5: 화면** — `render_wifi` 옆에서 `airplay`가 true면 Wi-Fi 표시 뒤에 `" AirPlay"`를 붙인다. LVGL 기본 글꼴의 영문이라 글꼴은 바꾸지 않는다.
- [ ] **Step 6: main 연결**
  - `app_main` 6단계: `web_server_start` 뒤에 `airplay_start(&(airplay_hooks_t){ .alarm_busy = session_active })`를 부르고, `airplay_set_name(settings.clipset)`, `airplay_set_enabled(!settings.airplay_disabled)`도 부른다.
  - `apply_settings`에서도 이름과 켜짐을 반영한다.
  - `ui_decorate`에서 `ui->airplay = airplay_active()`로 둔다.
  - 개발용 콘솔에 `airplay` 명령(상태·span·빠진 수 출력)을 더한다. **[제안]**
- [ ] **Step 7: 빌드 확인** — `idf.py build`가 경고 없이 끝나는지, 앱 크기가 4MB 슬롯의 몇 %인지 기록한다. PC 테스트·cppcheck도 모두 통과해야 한다(`bash tools/run_host_tests.sh`).
- [ ] **Step 8: 커밋(사용자 요청 시)** — `feat(airplay): AirPlay 1 수신기(RTSP·RTP·ALAC·mDNS)와 화면 표시`

---

### Task 9: [실물 확인] 집에서 아이폰으로

- [ ] `idf.py flash monitor` 뒤 아이폰 제어 센터 → AirPlay 목록에 "치이카와치 (usagi)"가 보인다
- [ ] 음악을 틀면 소리가 난다. ALAC 해독이 실패하면 설계 4.4의 대체 순서로 고친다
- [ ] 30분 연속 재생: 끊김이 없고, 10초 로그의 span이 250 근처에서 안정적이다
- [ ] 볼륨 막대가 먹는다. 멈춤·건너뛰기 뒤 2초 안팎으로 다시 나온다
- [ ] 재생 중 1~2분 뒤 미리 알림을 걸면, 미리 알림 시작과 함께 AirPlay가 끊기고 클립이 나온다. 알람 중에는 다시 붙지 않는다(453)
- [ ] 끝난 뒤, 그리고 멈춘 채 10초가 지난 뒤 `airplay` 콘솔과 로그에서 Wi-Fi 절전이 되돌아오고 화면의 "AirPlay"가 내려간 것을 확인한다
- [ ] 목록에 안 뜨면 TXT `cn=0,1`로 바꿔 본다
- [ ] 웹에서 AirPlay를 끄면 목록에서 사라지고, 다시 켜면 보인다
- [ ] 결과를 이 계획 "실행 메모"와 vault에 남긴다
