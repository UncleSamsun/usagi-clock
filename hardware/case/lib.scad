// 공용 도형. 모두 params.scad 좌표(y 위, z 앞)에서 쓴다.
include <params.scad>

// a = [x0, y0, z0, x1, y1, z1]
module bx(a) { translate([a[0], a[1], a[2]]) cube([a[3] - a[0], a[4] - a[1], a[5] - a[2]]); }

// y축 원기둥: 중심 (x, z), y0..y1. r2를 주면 원뿔
module ycyl(x, z, r, y0, y1, r2 = -1) {
    translate([x, y0, z]) rotate([-90, 0, 0]) cylinder(r1 = r, r2 = (r2 < 0 ? r : r2), h = y1 - y0);
}
// z축 원기둥: 중심 (x, y), z0..z1
module zcyl(x, y, r, z0, z1, r2 = -1) {
    translate([x, y, z0]) cylinder(r1 = r, r2 = (r2 < 0 ? r : r2), h = z1 - z0);
}
// x축 원기둥: 중심 (y, z), x0..x1
module xcyl(y, z, r, x0, x1) {
    translate([x0, y, z]) rotate([0, 90, 0]) cylinder(r = r, h = x1 - x0);
}

// 앞에서 본 둥근 네모(x-y). o만큼 키우거나(+) 줄인다(-)
module profile(o = 0) { offset(r = R + o) square([W - 2 * R, H - 2 * R], center = true); }

// 바깥 덩어리: 둥근 네모를 z로 늘이고 앞뒤 가장자리를 BEV만큼 모따기
module outer_body() {
    hull() {
        translate([0, 0, -D / 2]) linear_extrude(eps) profile(-BEV);
        translate([0, 0, -D / 2 + BEV]) linear_extrude(D - 2 * BEV) profile(0);
        translate([0, 0, D / 2 - eps]) linear_extrude(eps) profile(-BEV);
    }
}

// 두 점 사이 둥근 막대(선 묶음용)
module rod(a, b, r) { hull() { translate(a) sphere(r = r, $fn = 12); translate(b) sphere(r = r, $fn = 12); } }
module polyline(pts, r) { for (i = [0 : len(pts) - 2]) rod(pts[i], pts[i + 1], r); }
