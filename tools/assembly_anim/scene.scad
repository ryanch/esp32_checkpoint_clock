// Modules for the assembly animation. animate.py writes one small .scad file per
// frame that includes this and places everything with multmatrix().
// `stl_dir` is defined by the frame file.
$fn = 24;

module part(name) import(str(stl_dir, "/", name, ".stl"), convexity = 10);

// tube along a polyline
module cable(pts, d) {
    for (i = [0 : len(pts) - 2])
        hull() {
            translate(pts[i]) sphere(d = d, $fn = 10);
            translate(pts[i + 1]) sphere(d = d, $fn = 10);
        }
}

// Connector blocks: tip at the origin, cable leaving toward -X
module usb_plug() {
    color("#c9ccd1") translate([-3, 0, 0]) cube([6, 8.4, 2.8], center = true);
    color("#2b2b2e") translate([-9, 0, 0]) cube([7, 10, 5.5], center = true);
}
module spk_plug() {
    color("#f4f1e6") translate([-2.5, 0, 0]) cube([5, 4.5, 4], center = true);
}

// WT32-SC01 Plus mock-up in the top half's local frame, seated position.
// Front face on Y=0; port positions are approximate.
module board(w, h, zc, standoffs, lit) {
    translate([0, 0, zc]) {
        color("#26272b") translate([-w/2, 0.02, -h/2]) cube([w, 4.5, h]);      // display module
        color("#1d6b45") translate([-w/2 + 2, 4.5, -h/2 + 2]) cube([w - 4, 1.6, h - 4]);  // PCB
        color("#b9bcc2") translate([-14, 6.1, -9]) cube([20, 3, 18]);          // ESP32 module
        color("#f4f1e6") translate([22, 6.1, -14]) cube([8, 3.5, 6]);          // SPK socket
        color("#c9ccd1") translate([w/2 - 8, 5, -13]) cube([8, 4, 10]);        // USB-C socket
        color("#08090b") translate([-39, -0.15, -26]) cube([78, 0.2, 52]);     // glass
        if (lit) translate([0, -0.2, 0]) screen_art();
    }
    for (p = standoffs)
        color("#b89a50") translate([p[0], 10, p[1]]) rotate([-90, 0, 0]) cylinder(d = 5, h = 5, $fn = 6);
}

// speaker, face (cone) toward -Z, bottom on Z=0, centred in XY
module speaker(w, l, h) {
    color("#34363b") difference() {
        translate([-w/2, -l/2, 0.1]) cube([w, l, h]);
        for (x = [-w/4, w/4]) translate([x, 0, -1]) cylinder(d = l*0.8, h = 5);
    }
    for (x = [-w/4, w/4]) {
        color("#6d7078") translate([x, 0, 1.5]) cylinder(d = l*0.8, h = 1);
        color("#a9adb5") translate([x, 0, 0.8]) cylinder(d = l*0.28, h = 1);
    }
}

module adhesive() color("#f2c84b") translate([-20, -8, 0]) cube([40, 16, 1]);

module glue_dot() color("#ffd94a") scale([1, 1, 0.45]) sphere(d = 5);

// flat-blade screwdriver, tip at the origin, pointing toward -Y
module screwdriver() {
    color("#c4c8ce") translate([-4, 0, -0.8]) cube([8, 6, 1.6]);
    color("#c4c8ce") translate([0, 5, 0]) rotate([-90, 0, 0]) cylinder(d = 6, h = 60);
    color("#e0a100") translate([0, 65, 0]) rotate([-90, 0, 0]) cylinder(d = 17, h = 45, $fn = 8);
}
