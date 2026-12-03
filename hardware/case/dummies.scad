// 부품 모형(출력하지 않음). 맞춤과 간섭 검사용. case.scad에서 include한다.
// 바닥판을 밀어 올리는 검사(sweep)에 쓰려고 바닥판 쪽 모형은 볼록한 조각 하나씩으로 나눠 둔다.

// ---- 셸에 붙는 것 ----
module d_display() {
    bx([DISP_X0, DISP_Y0, DISP_ZF - DISP_PCB, DISP_X0 + DISP_W, DISP_Y0 + DISP_H, DISP_ZF]);           // 기판
    bx([GLASS_X0, DISP_Y0, DISP_ZF, GLASS_X0 + GLASS_W, DISP_Y0 + DISP_H, ZI - C]);                    // 유리·백라이트
    bx([DISP_X0 + 10, DISP_Y0 + 1, DISP_ZF - DISP_PCB - DISP_BACK, DISP_X0 + 80, DISP_Y0 + DISP_H - 1,
        DISP_ZF - DISP_PCB]);                                                                           // 뒷면 부품
    bx([-18.5, DISP_Y0 + DISP_H, DISP_ZF - DISP_PCB - DISP_BACK, -6, DISP_Y0 + DISP_H + 3, DISP_ZF - DISP_PCB]); // SD카드 돌출 [실측]
    for (h = DISP_HOLES) zcyl(h[0], h[1], 2.75, DISP_ZF - DISP_PCB - 2.6, DISP_ZF - DISP_PCB);       // 나사 머리
}

module d_dial() {
    x = DIAL_C[0]; y = DIAL_C[1];
    bx([x - DIAL_BODY[0] / 2, y - DIAL_BODY[1] / 2, ZI - DIAL_BODY[2], x + DIAL_BODY[0] / 2, y + DIAL_BODY[1] / 2, ZI - C]);
    bx([x - 3.5, y - 6, ZI - DIAL_BODY[2] - DIAL_PIN, x + 3.5, y + 6, ZI - DIAL_BODY[2]]);           // 핀(뒤로)
    zcyl(x, y, 3.5, ZI - C, D / 2 + 2);                                                                // 부싱
}
module d_knob() { zcyl(DIAL_C[0], DIAL_C[1], KNOB_R, D / 2 + 0.5, D / 2 + 0.5 + KNOB_L); }

module d_switch() {
    bx(SW_BOX);
    bx([18.5, SW_BOX[1] - 3, 9, 21.5, SW_BOX[1], 19.6]);                                               // 단자
}
module d_lever() { bx([17.6, SW_BOX[4] + C, SW_BOX[2], 22.4, SW_BOX[4] + 1.5, SW_BOX[5] + 0.5]); }   // 쉴 때 레버

// ---- 바닥판에 붙는 것(볼록 조각 단위) ----
module d_s3() {
    bx([S3X0, S3_BOT, S3ZB, S3X1, S3_TOP, S3_BODY_F]);                                                 // 기판
    bx([S3X0 + 3.71, S3_TOP, S3_BODY_F - 19.5, S3X0 + 21.71, S3_TOP + 3.1, S3ZF]);                     // 모듈+안테나
    for (x = [OTG_X, UART_X]) bx([x - USB_W / 2, S3_TOP, S3ZB, x + USB_W / 2, S3_TOP + USB_H, S3ZB + USB_D]);
    for (x = [OTG_X, UART_X]) bx([x - USB_W / 2, S3_BOT - 1.2, S3ZB + 1, x + USB_W / 2, S3_BOT, S3ZB + 6]); // USB 다리
    for (x = S3_ROWX) bx([x - 0.9, S3_BOT - 0.8, s3_pin_z(20) - 0.9, x + 0.9, S3_BOT, s3_pin_z(1) + 0.9]); // 납땜 아래 볼록
    bx([S3X1 - 18.66 - 2, S3_TOP, S3_BODY_F - 48.5, S3X1 - 6.39 + 2, S3_TOP + 2.5, S3_BODY_F - 44.5]); // RST·IO0
}
module d_antenna() { bx([S3X0 + 3.71, S3_TOP, S3_BODY_F, S3X0 + 21.71, S3_TOP + 3.1, S3ZF]); }

module d_amp() {
    bx([AMP_X0, AMP_BOT, AMP_Z0, AMP_X1, AMP_BOT + 1.6, AMP_Z1]);
    bx([AMP_X0, AMP_BOT + 1.6, 10.5, AMP_X0 + 5, AMP_BOT + 10, 18.5]);                                 // 스피커 단자 [실측]
    bx([AMP_X1 - 2.2, AMP_BOT - 1, AMP_Z0 + 1, AMP_X1 - 0.6, AMP_BOT, AMP_Z1 - 1]);                    // 핀 납땜 아래
}

module d_rtc() {
    bx([RTC_X0, RTC_BOT, RTC_Z0, RTC_X1, RTC_BOT + 1.6, RTC_Z1]);
    bx([RTC_X0 + 4.5, RTC_BOT + 1.6, -24, RTC_X1 - 3, RTC_BOT + 4.1, -6]);                             // 칩
    ycyl(BAT_C[0], BAT_C[1], BAT_R, RTC_BOT - BAT_H, RTC_BOT);                                         // 전지 홀더
}

module d_speaker() {
    ycyl(CUP_C[0], CUP_C[1], SPK_R, FLOOR + C, FLOOR + SPK_RIM_H);                                     // 테
    ycyl(CUP_C[0], CUP_C[1], SPK_RIM_IN, FLOOR + SPK_RIM_H, FLOOR + 15, SPK_MAG_R + 1);                // 바구니
    ycyl(CUP_C[0], CUP_C[1], SPK_MAG_R, FLOOR + 15, FLOOR + SPK_DEPTH);                                // 자석
}
