#!/bin/bash
# 원본 영상에서 "우! 나!" 클립 세트와 알람 노래 후보를 잘라 SD카드 폴더 구조(assets/sd)로 만들고,
# 영상 속 "우"·"나" 12개를 모두 후보 클립(assets/candidates)으로 만든다.
# 사용: tools/make_clips.sh <원본 영상> [SD 출력 폴더, 기본 assets/sd] [후보 출력 폴더, 기본 assets/candidates]
# 필요: ffmpeg, python3
# 규격: 클립은 모노 22,050Hz 64kbps, 노래는 모노 44.1kHz 128kbps. 최고점 -1dBFS로 맞춘다.
set -e
SRC=${1:?원본 영상 경로를 주세요}
OUT=${2:-"$(dirname "$0")/../assets/sd"}
CAND=${3:-"$(dirname "$0")/../assets/candidates"}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir -p "$OUT/clips/usagi" "$CAND"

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

# 영상 1.8~12.8초에 "우"(짧은 소리)와 "나"(긴 소리)가 1초 간격으로 번갈아 12번 나온다(-24dB 기준 구간).
# 후보 이름: u_<번호>_<시작초>s.mp3, na_<번호>_<시작초>s.mp3. 클립 세트를 바꾸려면 원하는 두 개를
# SD카드 /clips/<세트 이름>/에 01_…, 02_… 순서로 이름 붙여 넣는다.
SEGS="1.849 1.997
2.831 3.016
3.866 4.019
4.852 5.037
5.891 6.047
6.785 6.970
7.765 7.917
8.615 8.800
9.739 9.892
10.637 10.821
11.686 11.839
12.657 12.842"
i=0
while read -r s e; do
    i=$((i + 1))
    k=$(( (i + 1) / 2 ))
    if (( i % 2 == 1 )); then name="u_$k"; else name="na_$k"; fi
    clip "$s" "$e" "$CAND/${name}_${s}s.mp3"
done <<< "$SEGS"

# 기본 세트: 음량이 고르고 잡음이 적은 3번째 "우"(u_2)와 4번째 "나"(na_2). 2026-12-01 들어 보고 확인
clip 3.866 4.019 "$OUT/clips/usagi/01_u.mp3"
clip 4.852 5.037 "$OUT/clips/usagi/02_na.mp3"

# 영상 끝 음악(13.87~17.67초): 페이드 인 10ms, 끝 0.3초 페이드 아웃
ffmpeg -nostdin -v error -y -ss 13.873 -to 17.673 -i "$SRC" -vn -ac 1 -ar 44100 "$W/song.wav"
gain=$(peak_gain "$W/song.wav")
ffmpeg -nostdin -v error -y -i "$W/song.wav" -af "volume=${gain}dB,afade=t=in:st=0:d=0.01,afade=t=out:st=3.5:d=0.3" \
    -ac 1 -ar 44100 -b:a 128k "$OUT/clips/usagi/song_usagi_jingle.mp3"   # 테마 노래는 세트 폴더 안 song_ 이름
echo "song_usagi_jingle.mp3  13.87~17.67s  +${gain}dB"
