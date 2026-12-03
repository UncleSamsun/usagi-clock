// 치이카와치 케이스 — 맨 위 파일. OpenSCAD 2021.01에서 확인.
//
// part 값을 바꿔 보거나 명령줄에서 -D 'part="shell"' 처럼 넘긴다.
//   보기:  "assembly"(기본) "inside"(셸 숨김) "exploded"(펼침)
//   출력:  "shell" "plate" "cup" "bar" "sw_block" "s3_stop" "foot_screw" "foot_plain"
//          (출력 방향으로 눕혀 바닥 z=0에 놓는다)
//   검사:  "check_*" (check.py가 쓴다. 결과가 비어 있어야 통과)

include <lib.scad>
include <dummies.scad>
include <parts.scad>
include <wires.scad>

part = "assembly";
press = 0;      // 0 쉴 때, 1 바 끝까지 누름(보기용)

module to_view() { rotate([90, 0, 0]) children(); }        // 이 좌표 → OpenSCAD(Z 위, 앞 -Y)
module print_up(y0) { translate([0, 0, -y0]) rotate([90, 0, 0]) children(); }       // y가 위, 바닥 y0
module print_down(y1) { translate([0, 0, y1]) rotate([-90, 0, 0]) children(); }     // y가 아래, 맨 위 y1이 바닥

// ---------- 보기 ----------
module shell_side_dummies() { d_display(); d_dial(); d_switch(); }
module plate_side_dummies() { d_s3(); d_amp(); d_rtc(); d_speaker(); }

module colored_dummies() {
    color("#7F77DD") d_display();
    color("#3C3489") d_dial();
    color("#fff6dc") d_knob();
    color("#534AB7") { d_switch(); d_lever(); }
    color("#1D9E75") d_s3();
    color("#FAC775") d_antenna();
    color("#F0997B") d_amp();
    color("#EF9F27") d_rtc();
    color("#993C1D") d_speaker();
}
module colored_wires(dy = 0) {
    color("#D4537E") wires("S");
    color("#BA7517") translate([0, dy, 0]) wires("P");
}

module plate_group() {
    color("#e2c56f") plate();
    color("#D85A30", 0.55) cup();
    color("#888780") s3_stop();
    color("#3b3a38") feet();
    color("#1D9E75") d_s3(); color("#FAC775") d_antenna();
    color("#F0997B") d_amp(); color("#EF9F27") d_rtc(); color("#993C1D") d_speaker();
}

if (part == "assembly" || part == "inside") to_view() {
    if (part == "assembly") color("#f3d98b", 0.35) shell(); else color("#f3d98b") intersection() { shell(); bx([-100, -100, -100, 100, -10, 100]); }
    color("#f3d98b") bar(press);
    color("#888780") { sw_block(); washers(press); }
    plate_group();
    color("#7F77DD") d_display(); color("#3C3489") d_dial(); color("#fff6dc") d_knob();
    color("#534AB7") { d_switch(); d_lever(); }
    colored_wires();
}

if (part == "exploded") to_view() {
    color("#f3d98b", 0.35) shell();
    translate([0, 25, 0]) { color("#f3d98b") bar(); color("#888780") washers(); }
    color("#888780") sw_block();
    color("#7F77DD") d_display(); color("#3C3489") d_dial(); color("#fff6dc") translate([0, 0, 20]) d_knob();
    color("#534AB7") { d_switch(); d_lever(); }
    color("#D4537E") wires("S");
    translate([0, -70, 0]) { plate_group(); color("#BA7517") wires("P"); }
}

// 옆 단면: x = cut 평면에서 자르고 오른쪽(+x)에서 본다
cut = 45;
if (part == "section") to_view() intersection() {
    bx([-100, -100, -100, cut, 100, 100]);
    union() {
        color("#f3d98b") { shell(); bar(press); }
        color("#888780") { sw_block(); washers(press); }
        plate_group();
        color("#7F77DD") d_display(); color("#3C3489") d_dial(); color("#fff6dc") d_knob();
        color("#534AB7") { d_switch(); d_lever(); }
        colored_wires();
    }
}

// ---------- 출력 ----------
if (part == "shell") print_down(H / 2) shell();
if (part == "plate") print_up(-H / 2) plate();
if (part == "cup") print_down(CUP_TOP) cup();
if (part == "bar") print_down(BAR_C[1] + BAR[1] / 2) bar();
if (part == "sw_block") print_down(SWB_FL[2]) sw_block();
if (part == "s3_stop") print_up(FLOOR) s3_stop();
if (part == "foot_screw") print_up(-H / 2 - FOOT_H) translate([-FEET[0][0], 0, -FEET[0][1]]) foot(FEET[0][0], FEET[0][1], true);
if (part == "foot_plain") print_down(-H / 2 + 1.8) translate([-FEET[3][0], 0, -FEET[3][1]]) foot(FEET[3][0], FEET[3][1], false);

// ---------- 검사(비어 있어야 통과) ----------
// 바닥판 쪽을 아래로 80mm 끌어내린 자취. 볼록 조각마다 hull로 만든다
module sweep_down() { for (i = [0 : $children - 1]) hull() { children(i); translate([0, -80, 0]) children(i); } }
module plate_side_convex() {
    sweep_down() {
        bx([S3X0, S3_BOT, S3ZB, S3X1, S3_TOP, S3_BODY_F]);
        bx([S3X0 + 3.71, S3_TOP, S3_BODY_F - 19.5, S3X0 + 21.71, S3_TOP + 3.1, S3ZF]);
        bx([OTG_X - USB_W / 2, S3_TOP, S3ZB, OTG_X + USB_W / 2, S3_TOP + USB_H, S3ZB + USB_D]);
        bx([UART_X - USB_W / 2, S3_TOP, S3ZB, UART_X + USB_W / 2, S3_TOP + USB_H, S3ZB + USB_D]);
        bx([AMP_X0, AMP_BOT, AMP_Z0, AMP_X1, AMP_BOT + 1.6, AMP_Z1]);
        bx([AMP_X0, AMP_BOT + 1.6, 10.5, AMP_X0 + 5, AMP_BOT + 10, 18.5]);
        bx([RTC_X0, RTC_BOT, RTC_Z0, RTC_X1, RTC_BOT + 4.1, RTC_Z1]);
        ycyl(CUP_C[0], CUP_C[1], CUP_R, FLOOR + C, CUP_TOP);
        for (a = CUP_TABS) ycyl(CUP_C[0] + CUP_TAB_RR * cos(a), CUP_C[1] + CUP_TAB_RR * sin(a), CUP_TAB_R, FLOOR + C, FLOOR + CUP_TAB_H);
        bx([S3X0 - FIT - 1.5, FLOOR, S3ZB + 0.5, S3X0 + 1.5, S3_TOP + 1.2, S3ZB + 0.5 + S3_CLIP_L]);
        bx([S3X1 - 1.5, FLOOR, S3ZB + 0.5, S3X1 + FIT + 1.0, S3_TOP + 1.2, S3ZB + 0.5 + S3_CLIP_L]);
        bx([S3_STOP[0], FLOOR, S3_BODY_F + FIT, S3_STOP[1], S3_TOP - 0.3, S3_BODY_F + FIT + S3_STOP[2]]);
        // 둘레 턱은 FLOOR 아래로는 셸이 없어 지나가는 길에 걸릴 것이 없다 → 닫힌 상태 검사(check_closed)로 본다
    }
}
module shell_side_all() { shell(); shell_side_dummies(); d_lever(); sw_block(); bar(0); washers(0); }

if (part == "check_shell_dummies")   to_view() intersection() { shell(); shell_side_dummies(); }
if (part == "check_shell_bar")       to_view() intersection() { shell(); union() { bar(1 - C); washers(1); } }
if (part == "check_shell_swblock")   to_view() intersection() { shell(); sw_block(); }
if (part == "check_bar_dummies")     to_view() intersection() { union() { bar(1); washers(1); } union() { shell_side_dummies(); sw_block(); } }
if (part == "check_plate_dummies")   to_view() intersection() { union() { plate(); s3_stop(); } plate_side_dummies(); }
if (part == "check_cup")             to_view() intersection() { cup(); union() { plate_side_dummies(); s3_stop(); difference() { plate(); plate_slab(); } } }
if (part == "check_closed")          to_view() intersection() { union() { shell(); shell_side_dummies(); sw_block(); bar(1); }
                                                                union() { plate(); cup(); s3_stop(); plate_side_dummies(); } }
if (part == "check_sweep")           to_view() intersection() { shell_side_all(); plate_side_convex(); }
if (part == "check_wires")           to_view() intersection() { wires("all", true);
                                                                union() { shell(); shell_side_dummies(); sw_block(); bar(1); washers(1);
                                                                          plate(); cup(); s3_stop(); plate_side_dummies(); } }
