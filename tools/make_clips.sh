#!/bin/bash
# 원본 영상에서 "우! 나!" 클립 세트와 알람 노래 후보를 잘라 SD카드 폴더 구조(assets/sd)로 만든다.
# 사용: tools/make_clips.sh <원본 영상> [출력 폴더, 기본 assets/sd]
# 필요: ffmpeg, python3
# 규격: 클립은 모노 22,050Hz 64kbps, 노래는 모노 44.1kHz 128kbps. 최고점 -1dBFS로 맞춘다.
set -e
SRC=${1:?원본 영상 경로를 주세요}
OUT=${2:-"$(dirname "$0")/../assets/sd"}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir -p "$OUT/clips/default" "$OUT/sounds"

ffmpeg -nostdin -v error -y -i "$SRC" -vn -ac 1 -ar 22050 "$W/full.wav"

peak_gain() {   # 파일 → 최고점을 -1dB로 맞추는 증폭(dB)
    local p
    p=$(ffmpeg -nostdin -i "$1" -af volumedetect -f null - 2>&1 | sed -n 's/.*max_volume: \(-*[0-9.]*\) dB/\1/p')
    python3 -c "print(f'{-1 - ($p):.1f}')"
}

# 소리 구간(시작 끝, 초) → 앞 20ms·뒤 100ms 여유, 페이드 인 5ms·아웃 40ms
clip() {
    local s=$1 e=$2 out=$3 from to len gain
    from=$(python3 -c "print(f'{max(0.0, $s-0.02):.3f}')")
    to=$(python3 -c "print(f'{$e+0.10:.3f}')")
    len=$(python3 -c "print(f'{$to-$from:.3f}')")
    ffmpeg -nostdin -v error -y -ss "$from" -to "$to" -i "$W/full.wav" "$W/tmp.wav"
    gain=$(peak_gain "$W/tmp.wav")
    ffmpeg -nostdin -v error -y -i "$W/tmp.wav" \
        -af "volume=${gain}dB,afade=t=in:st=0:d=0.005,afade=t=out:st=$(python3 -c "print(f'{$len-0.04:.3f}')"):d=0.04" \
        -ac 1 -ar 22050 -b:a 64k "$out"
    echo "$(basename "$out")  ${s}~${e}s  +${gain}dB"
}

# 영상 1.8~12.8초에 "우"(짧은 소리)와 "나"(긴 소리)가 1초 간격으로 번갈아 12번 나온다.
# 그중 음량이 고르고 잡음이 적은 3번째 "우"와 4번째 "나"를 기본 세트로 쓴다(2026-12-01 들어 보고 확인).
clip 3.866 4.019 "$OUT/clips/default/01_u.mp3"
clip 4.852 5.037 "$OUT/clips/default/02_na.mp3"

# 영상 끝 음악(13.87~17.67초): 페이드 인 10ms, 끝 0.3초 페이드 아웃
ffmpeg -nostdin -v error -y -ss 13.873 -to 17.673 -i "$SRC" -vn -ac 1 -ar 44100 "$W/song.wav"
gain=$(peak_gain "$W/song.wav")
ffmpeg -nostdin -v error -y -i "$W/song.wav" -af "volume=${gain}dB,afade=t=in:st=0:d=0.01,afade=t=out:st=3.5:d=0.3" \
    -ac 1 -ar 44100 -b:a 128k "$OUT/sounds/usagi_jingle.mp3"
echo "usagi_jingle.mp3  13.87~17.67s  +${gain}dB"
