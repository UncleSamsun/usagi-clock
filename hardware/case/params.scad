// 치이카와치 케이스 치수. 단위 mm.
//
// 좌표: 원점은 상자 중심. x 오른쪽+, y 위+, z 앞+ (2026-12-03 3D 검토와 같은 좌표).
// 모든 모듈은 이 좌표로 그리고, case.scad 맨 끝에서 rotate([90,0,0])으로
// OpenSCAD 기본 좌표(Z 위, 앞이 -Y)로 돌린다.
//
// [실측] 표시는 docs/hardware/part-dimensions.md의 1차 값이다. 부품을 재면 여기 숫자만 고친다.
// C(0.05)는 "닿게 설계한 면"에 두는 아주 작은 틈이다. 간섭 검사에서 접촉과 겹침을 가르려고 둔다.

$fn = 48;
eps = 0.01;
C = 0.05;
FIT = 0.3;            // 끼우는 곳 틈

// ---- 바깥 상자 ----
W = 128; H = 72; D = 80;
R = 8;                // 앞에서 본 모서리 둥글기
BEV = 2;              // 앞뒤 면 가장자리 모따기
T = 2.5;              // 벽 두께
PLATE_T = 3;          // 바닥판 두께
FLOOR = -H/2 + PLATE_T;   // 바닥판 윗면 y -33
TOP_IN = H/2 - T;     // 천장 안쪽 y 33.5
ZI = D/2 - T;         // 앞뒤 벽 안쪽 z ±37.5
XI = W/2 - T;         // 옆벽 안쪽 x ±61.5

// ---- 화면: ILI9341 2.8" SPI (MSP2806 기판), 가로로 눕히고 J2 헤더가 왼쪽 ----
DISP_X0 = -58.9; DISP_Y0 = -27; DISP_W = 86; DISP_H = 50;
DISP_PCB = 1.6;
DISP_GLASS = 2.8;          // 유리 2.3 + 양면테이프 0.5 [실측]
DISP_BACK = 2.2;           // 뒷면 부품 최대 높이 [실측]
DISP_ZF = ZI - DISP_GLASS; // 기판 앞면 z 34.7
GLASS_X0 = DISP_X0 + 10.4; GLASS_W = 69.2;
AA = [57.6, 43.2]; AA_C = [-11, -2];
WIN_M = 0.8;               // 창을 AA보다 사방 0.8 크게
WIN_CH = 1.0;              // 창 바깥 모따기
DISP_HOLES = [[DISP_X0 + 6.92, DISP_Y0 + 3], [DISP_X0 + 6.92, DISP_Y0 + 47],
              [DISP_X0 + 83,   DISP_Y0 + 3], [DISP_X0 + 83,   DISP_Y0 + 47]];
DISP_SO_R = 2.75;          // 화면 기둥 반지름(M3 자가나사)
DISP_PILOT = 2.5;

// ---- 다이얼: EC11 (M7 부싱, 누름 스위치) ----
DIAL_C = [45, -2];
DIAL_HOLE = 7.4;
DIAL_BODY = [12, 12, 9];   // 몸체+받침 깊이 9로 넉넉히 [실측]
DIAL_PIN = 4.5;
KNOB_R = 10.6; KNOB_L = 13;

// ---- 스누즈 바 ----
BAR = [100, 6, 40]; BAR_C = [0, 42, 2]; BAR_R = 2.5;
BAR_TRAVEL = 3;
POST_X = 40; POST_Z = 2; POST_R = 2.5; POST_END = 28;   // 쉴 때 기둥 끝 y
POST_BORE = POST_R + FIT;
SLEEVE_R = 5.5; SLEEVE_END = 28;                         // 천장 아래 안내 통
SPRING_R = 3.75; SPRING_SEAT = 32;                       // 스프링 바깥지름 7 → 자리 7.5
SPRING_POCKET = 3;                                       // 바 밑면 스프링 홈 깊이
STEM_C = [20, 14]; STEM_R = 2; STEM_HOLE = 2.4;
STEM_END = 30.3;          // 끝까지 눌러도 스위치 몸통 위 0.3에서 멈춤(바가 윗면에 먼저 닿음). 레버 높이는 받침 와셔로 맞춤
WASHER_R = 3.5;                                          // 기둥 끝 M2 나사 와셔(바깥지름 7)

// ---- 스누즈 스위치 KW-10, 받침 블록 ----
SW_BOX = [17.15, 20.5, 8, 22.85, 27, 20.6];     // 몸체 [실측]
SW_HOLE_Y = 23.75; SW_HOLES_Z = [11.05, 17.55]; // M2 구멍 간격 6.5
SWB_X1 = 25.35;            // 받침 판 두께 2.5
SWB_FL = [31.5, 26.5, 29]; // 받침 날개 x 끝, y 아래·위
SWB_SCREW = [28, 14.3];    // 날개 → 천장 기둥 세로 나사(M2.5)
SWB_BOSS_R = 3.5;

// ---- 바닥판 고정 나사 기둥(셸 쪽, 위로 서는 기둥) ----
BOSSES = [[-50, 32], [50, 33], [-50, -32], [3, -34]];   // 오른쪽 뒤는 S3 밑이라 뒤 가운데로 옮김
BOSS_R = 3; BOSS_TOP = -28; BOSS_PILOT = 2.2;
FEET = [[-50, 32, 1], [50, 33, 1], [-50, -32, 1], [50, -32, 0]];   // 1 = 나사가 발 속으로
FOOT_R = 5; FOOT_H = 6;
SCREW_CLR = 2.8; SCREW_HEAD = 5.2; SCREW_HEAD_H = 2;

// ---- 바닥판 둘레 턱(셸 안쪽에 끼워 자리 잡기) ----
LIP_H = 2; LIP_W = 1.5;
LIP_X = 58.0; LIP_Z = ZI - FIT;      // 턱 바깥면

// ---- LOLIN S3 ----
S3X0 = 31.3;   // 오른쪽 뒤 걸쇠 벽이 셸 아래 테두리(x 58.3)를 지나가게
S3X1 = S3X0 + 25.4;
S3ZB = -37.0;                          // 뒷벽과 0.5 띄움
S3_BODY_F = S3ZB + 59.3;               // 기판 몸통 앞 끝 22.3
S3ZF = S3ZB + 65.3;                    // 안테나 앞 끝 28.3
S3_BOT = -26; S3_PCB = 1.6; S3_TOP = S3_BOT + S3_PCB;   // [실측] 두께
S3_ROWX = [S3X1 - 24.13, S3X1 - 1.27]; // 안쪽 줄, 바깥 줄
function s3_pin_z(k) = S3_BODY_F - 1.30 - 2.54 * (k - 1);
OTG_X = S3X1 - 6.49; UART_X = S3X1 - 18.89;
USB_W = 8.99; USB_D = 7.82; USB_H = 3.2;  // [실측] 높이
USB_HOLE = [12.5, 7.0];                    // 케이블 머리까지 들어가는 구멍
USB_HOLE_Y = S3_TOP + USB_H / 2;

// ---- 앰프 MAX98357A (핀 줄이 오른쪽, 단자가 왼쪽=스피커 방 쪽) ----
AMP_X0 = 7.0; AMP_X1 = AMP_X0 + 19.05; AMP_Z0 = 5.61; AMP_Z1 = AMP_Z0 + 17.78;
AMP_BOT = -28; AMP_HOLES = [[AMP_X0 + 2.54, 14.5 - 6.35], [AMP_X0 + 2.54, 14.5 + 6.35]];
AMP_SO_R = 2.5; AMP_PILOT = 2.0;

// ---- RTC DS3231 ZS-042 (헤더 떼고 전지가 아래) ----
// 뒤 가운데 나사 기둥(x 3)과 S3 뒤 왼쪽 잡이 사이에 놓는다
RTC_X0 = 6.7; RTC_X1 = 28.7; RTC_Z0 = -35; RTC_Z1 = 3;
RTC_BOT = -27;          // 기둥 6
RTC_HOLES = [[26.46, -5.48], [8.8, -5.48], [26.54, -31.41]];    // [실측] 클론마다 다름
RTC_SO_R = 2.2; RTC_PILOT = 1.7;
RTC_PAD_X = 17.7;       // 떼어 낸 6핀 헤더 자리(앞쪽 짧은 변)
BAT_C = [17.7, -22]; BAT_R = 10.5; BAT_H = 5.5;                   // 전지 홀더 [실측]

// ---- S3 잡이: 뒤 두 모서리 걸쇠 + 가운데 받침 두 줄 + 앞 멈춤쇠(따로 출력, 바닥에서 나사) ----
S3_CLIP_L = 6.5;        // 걸쇠 길이(z)
S3_CLIP_LIP = 0.8;      // 기판 위로 덮는 폭(패드에 안 닿게)
S3_RAILS_X = [[36, 38], [50.6, 52.6]];
S3_STOP = [38, 50, 6];  // 멈춤쇠 x0, x1, 길이(z)
S3_STOP_SCREW = [44, S3_BODY_F + FIT + 3];

// ---- 스피커 방(닫힌 통)과 스피커 ----
CUP_C = [-22, -6]; CUP_R = 26; CUP_WALL = 2; CUP_TOP = 19;
CUP_TABS = [180, 90, 270]; CUP_TAB_RR = 28; CUP_TAB_R = 3; CUP_TAB_H = 4;
CUP_WIRE = [34, -21, 1.6];     // 선 구멍: 방향(도), 높이, 반지름
SPK_R = 20; SPK_RIM_IN = 17.5; SPK_RIM_H = 2; SPK_DEPTH = 21; SPK_MAG_R = 11;   // [실측] 깊이
GRILLE_R = 16; GRILLE_HOLE = 2.4; GRILLE_PITCH = 4;

// ---- 배선 묶음 고리(뒷벽 안쪽) ----
TIE_C = [44, 2];

// ---- 스위치 받침이 돌지 않게 막는 천장 턱 ----
SWB_LEDGE = [SWB_FL[0] + C, SWB_FL[1], 10, SWB_FL[0] + 1.5, TOP_IN + eps, 18.6];
