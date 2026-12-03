// 출력하는 부품. case.scad에서 include한다.
//   shell     위·앞·뒤·옆이 한 덩어리. 윗면을 바닥에 두고 출력
//   plate     바닥판(S3 받침·앰프·RTC 기둥·그릴 포함)
//   cup       스피커 방(닫힌 통). 뚜껑을 바닥에 두고 출력
//   bar       스누즈 바(기둥·누름대 포함). 윗면을 바닥에 두고 출력
//   sw_block  스누즈 스위치 받침
//   s3_stop   S3 앞 멈춤쇠
//   foot      발(나사가 지나가는 것 3개, 막힌 것 1개)

// ================= 셸 =================
module cavity() { translate([0, 0, -ZI]) linear_extrude(2 * ZI) profile(-T); }

module shell_inside() {
    for (h = DISP_HOLES) zcyl(h[0], h[1], DISP_SO_R, DISP_ZF + C, ZI + eps);              // 화면 기둥
    for (s = [-1, 1]) ycyl(s * POST_X, POST_Z, SLEEVE_R, SLEEVE_END, TOP_IN + eps);         // 바 안내 통
    for (b = BOSSES) {                                                                      // 바닥판 나사 기둥 + 가까운 벽으로 이음
        ycyl(b[0], b[1], BOSS_R, FLOOR + C, BOSS_TOP);
        if (b[1] > 0) bx([b[0] - 1, FLOOR + C, b[1], b[0] + 1, BOSS_TOP, ZI + eps]);
        else bx([b[0] - 1, FLOOR + C, -ZI - eps, b[0] + 1, BOSS_TOP, b[1]]);
    }
    ycyl(SWB_SCREW[0], SWB_SCREW[1], SWB_BOSS_R, SWB_FL[2] + C, TOP_IN + eps);              // 스위치 받침 기둥
    bx(SWB_LEDGE);
    difference() {                                                                          // 묶음 고리
        bx([TIE_C[0] - 4, TIE_C[1] - 2.5, -ZI - eps, TIE_C[0] + 4, TIE_C[1] + 2.5, -ZI + 4]);
        bx([TIE_C[0] - 5, TIE_C[1] - 1.5, -ZI + 1.2, TIE_C[0] + 5, TIE_C[1] + 1.5, -ZI + 2.8]);
    }
}

module shell_cuts() {
    // 화면 창(바깥 모따기)
    wx = AA[0] / 2 + WIN_M; wy = AA[1] / 2 + WIN_M;
    hull() {
        bx([AA_C[0] - wx, AA_C[1] - wy, ZI - 1, AA_C[0] + wx, AA_C[1] + wy, D / 2 - WIN_CH]);
        bx([AA_C[0] - wx - WIN_CH - 0.1, AA_C[1] - wy - WIN_CH - 0.1, D / 2 + 0.1,
            AA_C[0] + wx + WIN_CH + 0.1, AA_C[1] + wy + WIN_CH + 0.1, D / 2 + 0.2]);
    }
    zcyl(DIAL_C[0], DIAL_C[1], DIAL_HOLE / 2, ZI - 1, D / 2 + 1);                         // 다이얼
    for (s = [-1, 1]) {
        ycyl(s * POST_X, POST_Z, POST_BORE, SLEEVE_END - 1, H / 2 + 1);                     // 바 기둥 구멍
        ycyl(s * POST_X, POST_Z, SPRING_R, SPRING_SEAT, H / 2 + 1);                         // 스프링 자리
    }
    ycyl(STEM_C[0], STEM_C[1], STEM_HOLE, TOP_IN - 1, H / 2 + 1);                           // 누름대 구멍
    for (h = DISP_HOLES) zcyl(h[0], h[1], DISP_PILOT / 2, DISP_ZF, DISP_ZF + 4.2);         // M3 자가나사, 앞면 1mm 남김
    for (b = BOSSES) ycyl(b[0], b[1], BOSS_PILOT / 2, FLOOR - 1, BOSS_TOP - 0.5);           // M2.5 자가나사
    ycyl(SWB_SCREW[0], SWB_SCREW[1], 1.1, SWB_FL[2], SWB_FL[2] + 4);
    // 뒤 USB-C(OTG) 구멍: 케이블 머리까지
    hull() for (sx = [-1, 1], sy = [-1, 1])
        zcyl(OTG_X + sx * (USB_HOLE[0] / 2 - 1.5), USB_HOLE_Y + sy * (USB_HOLE[1] / 2 - 1.5), 1.5, -D / 2 - 1, -ZI + 1);
}

module shell() {
    difference() {
        union() {
            difference() {
                outer_body();
                cavity();
                bx([-100, -100, -100, 100, FLOOR, 100]);
            }
            intersection() { shell_inside(); outer_body(); }
        }
        shell_cuts();
    }
}

// ================= 바닥판 =================
module plate_slab() { intersection() { outer_body(); bx([-100, -H / 2 - 1, -100, 100, FLOOR, 100]); } }

module lip() {
    difference() {
        bx([-LIP_X, FLOOR - eps, -LIP_Z, LIP_X, FLOOR + LIP_H, LIP_Z]);
        bx([-LIP_X + LIP_W, FLOOR - 1, -LIP_Z + LIP_W, LIP_X - LIP_W, FLOOR + LIP_H + 1, LIP_Z - LIP_W]);
        for (b = BOSSES) {
            ycyl(b[0], b[1], BOSS_R + FIT + 0.2, FLOOR - 1, FLOOR + LIP_H + 1);
            bx([b[0] - 1 - FIT, FLOOR - 1, b[1] > 0 ? b[1] : -ZI - 1, b[0] + 1 + FIT, FLOOR + LIP_H + 1, b[1] > 0 ? ZI + 1 : b[1]]);
        }
        for (a = CUP_TABS) ycyl(CUP_C[0] + CUP_TAB_RR * cos(a), CUP_C[1] + CUP_TAB_RR * sin(a), CUP_TAB_R + FIT, FLOOR - 1, FLOOR + LIP_H + 1);
    }
}

// S3 잡이(볼록 조각 단위. 바닥판 밀어 올리기 검사에서도 씀)
module s3_holders() {
    for (r = S3_RAILS_X) bx([r[0], FLOOR - eps, S3ZB + 8.5, r[1], S3_BOT - C, S3_BODY_F - 0.3]);   // 가운데 받침
    z0 = S3ZB + 0.5; z1 = S3ZB + 0.5 + S3_CLIP_L;
    // 왼쪽 뒤 걸쇠: 받침 + 벽 + 기판 위 덮개
    bx([S3X0 - FIT, FLOOR - eps, z0, S3X0 + 1.5, S3_BOT - C, z1]);
    bx([S3X0 - FIT - 1.5, FLOOR - eps, z0, S3X0 - FIT, S3_TOP + 1.2, z1]);
    bx([S3X0 - FIT - 1.5, S3_TOP + FIT, z0, S3X0 + S3_CLIP_LIP, S3_TOP + 1.2, z1]);
    // 오른쪽 뒤 걸쇠
    bx([S3X1 - 1.5, FLOOR - eps, z0, S3X1 + FIT, S3_BOT - C, z1]);
    bx([S3X1 + FIT, FLOOR - eps, z0, S3X1 + FIT + 1.0, S3_TOP + 1.2, z1]);   // 바깥 x 58.0: 셸 아래 테두리(58.3) 안쪽
    bx([S3X1 - S3_CLIP_LIP, S3_TOP + FIT, z0, S3X1 + FIT + 1.0, S3_TOP + 1.2, z1]);
}

module plate_posts() {
    for (h = AMP_HOLES) ycyl(h[0], h[1], AMP_SO_R, FLOOR - eps, AMP_BOT - C);
    for (h = RTC_HOLES) ycyl(h[0], h[1], RTC_SO_R, FLOOR - eps, RTC_BOT - C);
}

module screw_from_below(x, z, head = true) {   // 바닥에서 올리는 M2.5: 지나가는 구멍 + 접시머리 자리
    ycyl(x, z, SCREW_CLR / 2, -H / 2 - 1, FLOOR + 1);
    if (head) ycyl(x, z, 2.7, -H / 2 - eps, -H / 2 + 1.3, SCREW_CLR / 2);
}

module plate() {
    difference() {
        union() { plate_slab(); lip(); s3_holders(); plate_posts(); }
        // 스피커 그릴
        for (i = [-6 : 6], j = [-6 : 6]) {
            gx = CUP_C[0] + (i + (j % 2) * 0.5) * GRILLE_PITCH;
            gz = CUP_C[1] + j * GRILLE_PITCH * 0.866;
            if (norm([gx - CUP_C[0], gz - CUP_C[1]]) <= GRILLE_R - GRILLE_HOLE / 2)
                ycyl(gx, gz, GRILLE_HOLE / 2, -H / 2 - 1, FLOOR + 1, $fn = 16);
        }
        for (f = FEET) if (f[2] == 1) screw_from_below(f[0], f[1], false);   // 발 속 나사
            else ycyl(f[0], f[1], 2.1, -H / 2 - 1, -H / 2 + 2);              // 막힌 발 꽂이
        screw_from_below(BOSSES[3][0], BOSSES[3][1]);                          // 뒤 가운데
        for (a = CUP_TABS) screw_from_below(CUP_C[0] + CUP_TAB_RR * cos(a), CUP_C[1] + CUP_TAB_RR * sin(a));
        screw_from_below(S3_STOP_SCREW[0], S3_STOP_SCREW[1]);
        for (h = AMP_HOLES) ycyl(h[0], h[1], AMP_PILOT / 2, FLOOR - 1, AMP_BOT);
        for (h = RTC_HOLES) ycyl(h[0], h[1], RTC_PILOT / 2, FLOOR - 1, RTC_BOT);
    }
}

// ================= 스피커 방 =================
module cup() {
    ri = CUP_R - CUP_WALL;
    difference() {
        union() {
            ycyl(CUP_C[0], CUP_C[1], CUP_R, FLOOR + C, CUP_TOP, $fn = 96);
            for (a = CUP_TABS) ycyl(CUP_C[0] + CUP_TAB_RR * cos(a), CUP_C[1] + CUP_TAB_RR * sin(a), CUP_TAB_R, FLOOR + C, FLOOR + CUP_TAB_H);
        }
        ycyl(CUP_C[0], CUP_C[1], ri, FLOOR - 1, CUP_TOP - CUP_WALL, $fn = 96);
        for (a = CUP_TABS) ycyl(CUP_C[0] + CUP_TAB_RR * cos(a), CUP_C[1] + CUP_TAB_RR * sin(a), 1.1, FLOOR - 1, FLOOR + CUP_TAB_H - 0.6);
        // 스피커 선 구멍(조립 후 글루건으로 막음)
        translate([CUP_C[0], CUP_WIRE[1], CUP_C[1]]) rotate([0, 90 - CUP_WIRE[0], 0]) cylinder(r = CUP_WIRE[2], h = CUP_R + 2, $fn = 16);
    }
    // 스피커 가운데 맞춤 고리 + 테 누름 고리
    difference() { ycyl(CUP_C[0], CUP_C[1], ri + eps, FLOOR + C, FLOOR + SPK_RIM_H, $fn = 96);
                   ycyl(CUP_C[0], CUP_C[1], SPK_R + FIT, FLOOR - 1, FLOOR + SPK_RIM_H + 1, $fn = 96); }
    // 테 누름 고리: 뚜껑을 바닥에 두고 출력하므로 위쪽을 45°로 깎아 서포트 없이 나오게 한다
    rin = SPK_RIM_IN + 0.5; y0 = FLOOR + SPK_RIM_H + C; y1 = y0 + 2;
    difference() { ycyl(CUP_C[0], CUP_C[1], ri + eps, y0, y1 + (ri - rin), $fn = 96);
                   ycyl(CUP_C[0], CUP_C[1], rin, FLOOR, y1, $fn = 96);
                   ycyl(CUP_C[0], CUP_C[1], rin, y1 - eps, y1 + (ri - rin) + eps, ri + eps, $fn = 96); }
}

// ================= 스누즈 바 =================
module bar(press = 0) {
    y0 = BAR_C[1] - BAR[1] / 2;
    translate([0, -BAR_TRAVEL * press, 0]) difference() {
        union() {
            hull() for (sx = [-1, 1], sy = [-1, 1], sz = [-1, 1])
                translate([BAR_C[0] + sx * (BAR[0] / 2 - BAR_R), BAR_C[1] + sy * (BAR[1] / 2 - BAR_R), BAR_C[2] + sz * (BAR[2] / 2 - BAR_R)])
                    sphere(r = BAR_R, $fn = 24);
            for (s = [-1, 1]) ycyl(s * POST_X, POST_Z, POST_R, POST_END, y0 + eps);
            ycyl(STEM_C[0], STEM_C[1], STEM_R, STEM_END, y0 + eps);
        }
        for (s = [-1, 1]) {
            difference() {   // 스프링 홈(기둥 둘레)
                ycyl(s * POST_X, POST_Z, SPRING_R, y0 - 1, y0 + SPRING_POCKET);
                ycyl(s * POST_X, POST_Z, POST_R, y0 - 2, y0 + SPRING_POCKET + 1);
            }
            ycyl(s * POST_X, POST_Z, 0.8, POST_END - 1, POST_END + 6);   // 기둥 끝 M2 자가나사
        }
    }
}
module washers(press = 0) { for (s = [-1, 1]) ycyl(s * POST_X, POST_Z, WASHER_R, POST_END - 0.5 - BAR_TRAVEL * press, POST_END - BAR_TRAVEL * press - C); }

// ================= 스위치 받침 =================
module sw_block() {
    difference() {
        union() {
            bx([SW_BOX[3] + C, SW_BOX[1], SW_BOX[2], SWB_X1, SWB_FL[2] - C, SW_BOX[5]]);
            bx([SW_BOX[3] + C, SWB_FL[1], SW_BOX[2], SWB_FL[0], SWB_FL[2] - C, SW_BOX[5]]);
        }
        for (z = SW_HOLES_Z) xcyl(SW_HOLE_Y, z, 0.85, SW_BOX[3] - 1, SWB_X1 + 1);   // M2 자가나사
        ycyl(SWB_SCREW[0], SWB_SCREW[1], 1.4, SWB_FL[1] - 1, SWB_FL[2] + 1);        // M2.5 세로 나사
    }
}

// ================= S3 앞 멈춤쇠 =================
module s3_stop() {
    difference() {
        bx([S3_STOP[0], FLOOR + C, S3_BODY_F + FIT, S3_STOP[1], S3_TOP - 0.3, S3_BODY_F + FIT + S3_STOP[2]]);
        ycyl(S3_STOP_SCREW[0], S3_STOP_SCREW[1], 1.1, FLOOR, FLOOR + 6);
    }
}

// ================= 발 =================
module foot(x, z, screw) {
    difference() {
        ycyl(x, z, FOOT_R, -H / 2 - FOOT_H, -H / 2);
        if (screw) {
            ycyl(x, z, SCREW_CLR / 2, -H / 2 - FOOT_H - 1, -H / 2 + 1);
            ycyl(x, z, SCREW_HEAD / 2 + 0.2, -H / 2 - FOOT_H - 1, -H / 2 - 3);
        }
    }
    if (!screw) ycyl(x, z, 1.9, -H / 2 - eps, -H / 2 + 1.8);
}
module feet() { for (f = FEET) foot(f[0], f[1], f[2] == 1); }
