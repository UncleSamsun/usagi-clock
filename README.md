# 치이카와치 (CHIIKAWATCH)

ESP32-S3로 만드는 탁상 알람시계예요(저장소 이름은 `usagi-clock`). 알람 몇 분 전부터 1초마다 짧은 클립("우! 나!")을 반복하다가, 정각에 본 알람 노래를 울려요. 알람·소리·볼륨은 같은 Wi-Fi 안에서 휴대폰 웹 페이지로 설정해요.

시계마다 클립 세트를 하나 골라 모든 알람에 써요. 그 세트 이름이 시계 별명이 되어 화면과 웹 페이지에 보여요(예: `usagi`, `momonga`).

> `assets/`의 클립과 노래는 치이카와 영상에서 잘라 낸 것으로, 저작권은 원저작자에게 있어요. 개인용 시계에 넣으려고 함께 두었고, 이 저장소의 라이선스 대상이 아니에요.

## 하드웨어

| 부품 | 모델 | 연결 |
|---|---|---|
| MCU | WeMos LOLIN S3 V1.0.0 (ESP32-S3, 16MB 플래시, 8MB 옥탈 PSRAM) | — |
| 디스플레이 | 2.8인치 ILI9341 240×320 IPS (SD 슬롯 내장) | SPI |
| 오디오 앰프 | MAX98357A + 40mm 4Ω 3W 스피커 | I2S |
| RTC | DS3231 + CR2032 | I2C |
| 버튼 | 스누즈 바 + KW-10 마이크로 스위치 | GPIO |
| 전원 | USB-C 5V | — |

## 구조

```
components/
  alarm_core/     알람 판단: 다음 울림 시각, 회차 상태 머신(미리 알림·스누즈·자동 정지·합치기)
  snooze_button/  스누즈 바: 디바운스와 짧게/길게 판별, GPIO 폴링
  ds3231/         RTC 드라이버(직접 작성): BCD 레지스터 변환, I2C
  timekeeper/     RTC ↔ 시스템 시간 ↔ SNTP, 유효 시간 범위
  ui_text/        화면 문자열(12시간제, 날짜, 남은 시간)
  display_ui/     ILI9341 + LVGL 화면, 백라이트 PWM
  audio/          SD카드, MP3 해독(minimp3), 재생 결정(실패 시 비프), 클립 캐시, I2S
  app_config/     설정 값·검사·야간 밝기, NVS 저장 형식(버전·CRC)
  net/            Wi-Fi 정책(STA/설정 모드), SNTP, mDNS, 캡티브 포털 DNS
  web_api/        REST API, JSON 검사, 업로드, 웹 펌웨어 업데이트
main/             부팅 순서, 알람 서비스(FreeRTOS 작업), 개발용 콘솔, 핀 배정
web/              아이폰용 설정 페이지(HTML/CSS/JS, 펌웨어 안에 함께 들어감)
test/host/        PC 단위 테스트(Unity)
tools/            테스트 스크립트, 음원 만들기, 웹 미리보기 서버
assets/           SD카드용 기본 음원(sd/)과 후보 클립(candidates/)
docs/             설계 문서와 구현 계획
```

**파일 규칙:** ESP-IDF 헤더를 쓰는 파일은 이름이 `_esp.c`로 끝나요. 나머지 `components/*/*.c`는 ESP-IDF 없이 컴파일되는 순수 C라서, 같은 소스를 펌웨어와 PC 테스트에서 함께 컴파일하고 커버리지와 정적 분석을 받아요.

## 개발 환경

- ESP-IDF **v6.1** (Windows: ESP-IDF Installation Manager v0.21.1, 설치 경로 `C:\esp\v6.1\esp-idf`, 기능 `core` + `ide`)
- 편집기: VS Code + ESP-IDF 확장 (`ESP-IDF: Select Current ESP-IDF Version`에서 v6.1 선택)
- PC 테스트: WSL2 Ubuntu 24.04 + `build-essential cmake ninja-build gcovr cppcheck`

## 빌드와 테스트

펌웨어(ESP-IDF 터미널):

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

PC 단위 테스트(WSL):

```bash
./tools/run_host_tests.sh
```

빌드 → 테스트 → 커버리지(gcovr, 라인 90% 이상) → 정적 분석(cppcheck)을 차례로 돌려요. 커버리지 리포트는 `build-host/coverage/index.html`에 생겨요.

실제 MP3로 음 높이까지 확인하는 테스트는 테스트용 사인파 파일이 있어야 돌아요(없으면 건너뜀).

```bash
sudo apt install -y ffmpeg
test/host/fixtures/make_fixtures.sh
```

시계 없이 설정 페이지만 PC 브라우저로 보려면(Node.js 18 이상):

```bash
node tools/web_preview.mjs        # http://localhost:8080
```

`web/` 파일을 그대로 주고, `/api/...`는 메모리 안의 가짜 데이터로 펌웨어와 같은 모양으로 답해요. 올린 파일은 저장하지 않고, 서버를 끄면 처음 상태로 돌아가요.

## 개발용 콘솔

`idf.py monitor`에서 `chiikawatch>` 프롬프트로 명령을 쓸 수 있어요. 웹 설정이 없어도 시험할 수 있게 만든 거예요.

| 명령 | 예 |
|---|---|
| 시간 설정(UTC 초) | `settime 1794780000` (PowerShell: `[DateTimeOffset]::UtcNow.ToUnixTimeSeconds()`) |
| 지금 시각 | `time` |
| 알람 | `alarm add 1 07:00 1f 5 work` (요일 비트: 월=01 … 일=40, 매일 7f, 평일 1f, 한 번 0), `alarm list`, `alarm del 1` |
| 클립 세트(시계 별명) | `clipset` (보기), `clipset momonga` (바꾸기) |

## SD카드

FAT32로 포맷하고 아래처럼 넣어요. 파일 이름은 한글도 돼요.

```
/clips/usagi/01_u.mp3                 클립 세트(테마) "usagi": 미리 알림 클립 ①
/clips/usagi/02_na.mp3                클립 ② (이름 순서대로 1초마다 번갈아)
/clips/usagi/song_usagi_jingle.mp3    이 세트의 본 알람 노래(song_으로 시작)
/sounds/<노래>.mp3                    (선택) 세트에 노래가 없을 때 쓰는 예비 노래
```

클립 세트 하나가 클립 ①·②와 알람 노래를 함께 가진 테마예요. 시계는 고른 세트 하나를 모든 알람에 써요. 웹 페이지 "소리" 탭의 "이 시계에 쓰기"로 고르거나 콘솔의 `clipset`으로 바꿔요. 세트에 노래가 없으면 `/sounds`의 첫 곡을, 그것도 없으면 비프음을 울려요. 고른 세트 폴더가 없으면 미리 알림도 비프음이에요.

기본 음원은 `assets/sd/`에 같은 구조로 들어 있어요. 그 안의 내용을 카드 루트에 그대로 복사하면 돼요. 영상 속 "우"·"나" 12개는 `assets/candidates/`에 후보로 있어요(`u_<번호>_<영상 시작초>s.mp3`). 다른 조합을 쓰려면 두 개를 골라 카드의 `/clips/<세트 이름>/`에 `01_…`, `02_…` 이름으로, 노래는 `song_…` 이름으로 넣으면 돼요. 원본 영상에서 둘 다 다시 만들려면 `tools/make_clips.sh <영상 파일>`을 실행해요(ffmpeg 필요).

카드를 빼지 않고 웹 페이지 "소리" 탭에서 올려도 돼요. 세트 이름을 적고 ①(1초마다 첫 번째)·②(두 번째)·알람 노래 세 칸을 모두 채워 "업로드"를 누르면 `/clips/<세트>/`에 `01_…`, `02_…`, `song_…`로 저장돼요. 같은 세트가 이미 있으면 확인한 뒤 세 파일을 통째로 바꿔요. 클립이 1초보다 길면 올리기 전에 알려 줘요. 세트 카드를 누르면 펼쳐져서 ①·②·노래를 폰에서 들어 볼 수 있고, 세트는 통째로만 지워요.

SD카드가 없거나 파일이 깨져 있어도 알람은 비프음으로 울려요.

## 라이선스

추후 결정
