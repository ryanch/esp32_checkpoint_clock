include <BOSL2/std.scad>;
include <BOSL2/threading.scad>;

// Alarm clock case in two parts plus a printed screw:
//   top   - screen pocket + back plate. The screen's 4 standoffs seat in hollow
//           bosses and are screwed from the back. Print back-plate-down, no overhangs.
//   base  - flat-bottomed wedge. The top half rests on it and one screw, driven
//           from the open back of the base, pulls the top half against it.
//   screw - printed M10-style slotted screw. Passes through a clearance hole in the
//           base and threads into the top half's back plate. Print head-down.
// The base also has a downward-facing speaker pocket in its underside, at the front.
// Local axes: X = width, Y = front(0) to back, Z = up. The assembly is then
// tilted back by `tilt` and dropped so the lowest point sits on Z=0.

part = "base";    // "assembly", "top" (print orientation), "base", "screw", "cover", "cover_screw" or "feet" (print orientation)
print_outer_wall = 1;  // 1 = full top half, 0 = back plate + bosses only (fast test print)

/* [Base options] */
add_holes_for_feet  = true;   // true = rubber/printed foot pockets in the underside of the base, false = flat solid bottom
add_speaker_cavity  = true;   // true = speaker pocket, cover recess, cover screw holes and wire hole; false = none of these

/* [Screen] */
screen_w    = 92;    // mm, screen width
screen_h     = 60;    // mm, screen height as seen from the front
screen_thk   = 6+4;     // mm, thickness of the screen module itself
corner_r     = 3;     // screen corner radius
fit_clear    = 0.4;   // per-side slide clearance (main fit knob)

/* [Standoffs] */
standoff_h   = 5;     // standoff height
standoff_d   = 5;     // standoff outer size (hex across flats or diameter)
ring_clear   = 0.3;   // extra gap around the standoff inside its boss
ring_wall    = 1.2;   // boss wall thickness
ring_h       = 3+2;     // boss height above the back plate
screw_clear  = 2.7;   // hole the standoff screws pass through (M2.5)
slot_len_mult = 2;   // screen screw holes are slots this many times their diameter long (along Z)
boss_dx          = 75.14; // mm, boss centre spacing, left to right
boss_dz          = 51.39; // mm, boss centre spacing, front to back
boss_right_inset = 10.34; // mm, right bosses' centre to the inside of the right wall
boss_front_inset = 5.61;  // mm, front bosses' centre to the inside of the front wall

/* [Friction bumps] */
// Small ridges on the screen pocket walls (measured from the WT32-SC01 Plus desk case
// back) that grip the screen by friction. Each protrudes bump_h into the pocket.
bump_h       = 0.7;   // protrusion into the pocket
bump_flat    = 0.2;   // flat step at the base of the ridge before it tapers to a point
bump_w       = 1;     // ridge width along Y (depth)
bump_len     = 7.6;   // ridge length along its wall
bump_y_a     = 2.45;  // centre depth behind the front face, first set (top/bottom walls)
bump_y_b     = 3.45;  // centre depth, second set (top/bottom walls, and left/right walls)

/* [Shell] */
wall         = 1.5;   // general shell thickness
plate_wall   = 3;     // back plate of the top half
tilt         = 30;    // degrees the screen leans back from vertical
case_depth   = 60;    // length along the screen's axis (before tilt)
back_w       = 75;    // outer width of the narrow back face of the base
back_h       = 30;    // outer height of the narrow back face of the base
base_wall    = 3;     // base wall the top half is screwed against
side_extra   = 20;    // extra material added to each of the top half's left and right walls
front_lip    = 1.5;     // thickness of the front lip that hides the right-hand cable cavity
cavity_frac  = 0.5;   // fraction of the pocket height (local Z) the right-hand cable cavity occupies, from the bottom edge

/* [Securing screw (top half to base)] */
mount_z      = 14;    // height of the screw above the bottom of the top half
screw_d      = 10;    // printed screw major diameter
screw_pitch  = 1.5;   // thread pitch
thread_slop  = 0.1;   // BOSL2 $slop for the threaded hole in the top half (widens it by 4x this)
mount_clear  = screw_d + 0.8;   // clearance hole in the base wall
mount_boss_d = screw_d + 6;     // threaded boss in the top half (3mm wall round the thread)
mount_boss_h = ring_h/2;        // boss height above the back plate (half the screen bosses)
screw_head_d = 16;    // screw head diameter (must fit through driver_d)
screw_head_h = 4;     // screw head height
blade_w      = 2;     // screwdriver slot width
blade_depth  = 2;     // screwdriver slot depth
seat_gap     = 0.2;   // clearance between the top half and its seat in the base

/* [Base back access] */
driver_d     = 18;     // hole in the back for the screwdriver (aimed at the securing screw)

/* [USB cable path] */
// Runs from behind the screen on the right-hand side (viewed from the front),
// through the back plate of the top half, through the base, out the back.
cable_d      = 12;    // cable hole diameter
cable_edge   = 3;     // wall left between the cable hole and the side of the shell
cable_exit_x = -28;   // where the hole leaves the back of the base (+X = right from the front); same side as the base's cable entrance
cable_exit_z = 16;    // ... and its height above the bottom of the back face

/* [Zip tie tie-down] */
// Two vertically stacked holes in the back plate, to the left of the cable hole, for a zip tie loop.
zip_d        = 4;     // hole diameter
zip_sep      = 2;     // gap between the two holes (edge to edge)
zip_gap      = 4;     // gap between the cable hole and the nearer zip tie hole

/* [Base seat-face recesses] */
head_cav_d     = 6;   // recess diameter for each screw head
head_cav_depth = 1.5;// recess depth (kept shallow so it doesn't break through the tapered outer surface)
slot_depth     = 10;  // depth of the cable slot

/* [Ventilation] */
// Small holes through the print-back wall of the top half. In the print orientation
// that is the wall at local +Z (the top edge of the screen as mounted), so the holes
// run along Z. Rows are clustered on the middle of the open
// pocket depth (in front of the back plate), with the same pitch up/down as left/right.
vent_d       = 1.5;     // hole diameter
vent_rows    = 4;     // rows of holes
vent_pad     = 0.05;  // padding from the wall edges, as a fraction of its width
vent_pitch   = 2.5;   // hole centre spacing, both along a row and between rows

/* [Speaker pocket] */
// Pocket in the underside of the base for a downward-facing speaker, at the front
// (tallest part of the base). A wire hole runs straight up from its ceiling into the
// cable slot in the seat face. World coordinates (base print orientation).
spk_w        = 80;    // speaker width (X)
spk_l        = 40;    // speaker length (Y)
spk_h        = 19.5;    // pocket depth (15mm speaker + 1mm spare)
spk_clear    = 0.4;   // per-side clearance round the speaker
spk_front    = 3.4;   // material left in front of the pocket (cover recess leaves 2mm at the front face)
spk_wire_d   = 10;     // wire hole diameter
spk_wire_x   = 15;    // wire hole X, clear of the screwdriver bore at X=0
spk_wire_y   = 30;    // wire hole Y, lands in the cable slot
spk_wire_top = 45;    // wire hole top, inside the cable slot (its floor is ~42.6 here)

/* [Speaker cover] */
// 1mm perforated plate that closes the speaker pocket. It sits in a 1mm recess in the
// underside of the base so its outer face is flush with Z=0, and is held by two printed
// flat-head screws through rounded-triangle tabs on its left and right.
cover_thk     = 1;     // plate thickness
cover_margin  = 3;     // plate overhang past the pocket at the sides and back (rests on the base)
cover_y0      = 2.2;   // front edge of the plate: 2mm of base stays in front of the recess (2 + cover_clear)
cover_clear   = 0.2;   // per-side gap between the plate and its recess
cover_round   = 3;     // plate corner radius
tab_r         = 13;    // tab circumradius (tab must leave a rim round the countersunk head)
tab_round     = 3;     // tab corner radius
grille_d      = 3;     // sound hole diameter
grille_pitch  = 5;     // sound hole spacing along a row (rows are staggered)
grille_pad    = 3;     // solid border kept inside the pocket outline
cscrew_d      = 6;     // printed cover screw major diameter (1.5x the original M4)
cscrew_pitch  = 1.05;  // thread pitch
cscrew_len    = 10.5;     // shank length under the head (all of it goes into the base)
cscrew_head_d = 10.5;     // flat head diameter
cscrew_head_h = 1;     // flat head height (= cover_thk so it ends up flush)
cscrew_clear  = cscrew_d + 0.6;   // clearance hole in the tab
cscrew_cs     = 0.3;   // extra countersink clearance round the head

$fn = 48;

e = 0.01;

// derived
in_w   = screen_w + 2*fit_clear;
in_h   = screen_h + 2*fit_clear;
out_w  = in_w + 2*wall;
out_h  = in_h + 2*wall;
out_r  = corner_r + wall;
top_w  = out_w + 2*side_extra;                     // top half outer width (thicker left / right walls)

plate_in  = screen_thk + standoff_h + fit_clear;   // inner face of back plate
top_depth = plate_in + plate_wall;                 // depth of the top half

sx_r = in_w/2 - boss_right_inset;                  // left / right standoff X positions
sx_l = sx_r - boss_dx;
sz = [wall + boss_front_inset,                     // standoff Z positions (front, back)
      wall + boss_front_inset + boss_dz];

ring_id = standoff_d + ring_clear;
ring_od = ring_id + 2*ring_wall;
slot_off = (slot_len_mult - 1)*screw_clear/2;      // slot end-circle centre offset from the hole centre

cable_x = in_w/2 - cable_d/2 - cable_edge;         // cable hole centre, right-hand side
cable_z = wall + fit_clear + screen_h/2;           // ... halfway up the screen

zip_span = 2*zip_d + zip_sep;                      // edge-to-edge width of the hole pair
zip_x    = cable_x - cable_d/2 - zip_gap - zip_span/2;   // centre of the pair, left of the cable hole
zip_dzs  = [-(zip_d + zip_sep)/2, (zip_d + zip_sep)/2];   // hole offsets in Z (stacked vertically)

// speaker cover geometry (world XY, pocket opening is X +-spk_px, Y spk_front..spk_py1)
spk_px  = spk_w/2 + spk_clear;
spk_py1 = spk_front + spk_l + 2*spk_clear;
cover_w  = 2*(spk_px + cover_margin);
cover_y1 = spk_py1 + cover_margin;
cover_l  = cover_y1 - cover_y0;
cover_cy = (cover_y0 + cover_y1)/2;
tab_x    = cover_w/2 + tab_r/2 - 1;                // tab centre; its flat inner edge overlaps the plate by 1mm

// shank under the head: through the base wall and seat gap, then the back plate and
// the full boss (tip ends flush with the boss top)
screw_len = base_wall + seat_gap + plate_wall + mount_boss_h;

// vent grid on the print-back wall
vent_x_span = out_w*(1 - 2*vent_pad);
vent_cols   = floor(vent_x_span/vent_pitch) + 1;
vent_y_mid  = plate_in/2;                          // rows cluster on the middle of the open depth


// thin rounded-corner slab (rounded edges run along Y), bottom on z0
module slab(w, h, r, y0, t, z0 = 0)
    translate([0, y0, z0])
        cuboid([w, t, h], rounding=min(r, w/2 - 0.01, h/2 - 0.01), edges="Y",
               anchor=FRONT+BOTTOM);

// lean everything back by `tilt` and drop it so the lowest point sits on Z=0
module tilted()
    translate([0, 0, case_depth*sin(tilt)])
        rotate([-tilt, 0, 0]) children();

// ---------- top half ----------
module top_block() slab(top_w, out_h, out_r, 0, top_depth, 0);

module top_pocket() slab(in_w, in_h, corner_r, -1, plate_in + 1, wall);

// USB cable clearance in the extra right-hand material. It opens into the side of the
// screen pocket but is roofed over at the front by solid material, so from the front the
// case looks closed (printed back-plate-down, that roof is a bridge). It runs from the front
// lip back to the inner face of the back plate, over `cavity_frac` of the pocket height,
// starting `corner_r` above the pocket's bottom edge (local Z = wall).
module cable_cavity() {
    x0 = in_w/2 - 1;                                // overlaps the pocket so there is no sliver
    x1 = top_w/2 - wall;                            // leaves the normal skin on the outside
    h  = in_h*cavity_frac;
    translate([x0, front_lip, wall + corner_r])     // raised by the pocket's corner radius so the rounded corner keeps material behind it
        cube([x1 - x0, plate_in - front_lip, h]);
}

// ridge prism: base on x=0, tip toward +X, runs along Z (centred), centred on Y=0
module bump() {
    linear_extrude(height=bump_len, center=true)
        polygon([[-bump_flat, -bump_w/2], [bump_flat, -bump_w/2], [bump_h, 0],
                 [bump_flat, bump_w/2], [-bump_flat, bump_w/2]]);
}

// friction ridges on the pocket walls. Pocket centre is (0, pocket_cz).
// The right wall's lower ridge is omitted: it would sit in the cable cavity opening.
module pocket_bumps() {
    pz = wall + in_h;
    cz = wall + in_h/2;
    // bottom / top walls, ridges run along X
    for (x = [-19.2, 19.2])
        translate([x, bump_y_a, wall]) rotate([0, -90, 0]) bump();
    for (x = [-31.7, 31.7])
        translate([x, bump_y_b, pz]) rotate([0, 90, 0]) bump();
    // left wall, ridges run along Z
    for (dz = [-16.45, 16.85])
        translate([-in_w/2, bump_y_b, cz + dz]) bump();
    // right wall (upper ridge only)
    translate([in_w/2, bump_y_b, cz + 16.85]) rotate([0, 0, 180]) bump();
}

module top_half() {
    difference() {
        union() {
            if (print_outer_wall == 1)
                difference() { top_block(); top_pocket(); cable_cavity(); }
            else
                slab(top_w, out_h, out_r, plate_in, plate_wall, 0);

            if (print_outer_wall == 1) pocket_bumps();

            // solid bosses for the screen screws
            // (elongated along Z by the same offset as the screw slots)
            for (x = [sx_l, sx_r], z = sz)
                hull() for (dz = [-slot_off, slot_off])
                    translate([x, plate_in + e, z + dz])
                        ycyl(d=ring_od, l=ring_h, anchor=BACK);

            // threaded boss for the securing screw
            translate([0, plate_in + e, mount_z])
                ycyl(d=mount_boss_d, l=mount_boss_h, anchor=BACK);
        }

        // screw holes through the bosses and back plate (screwed from behind)
        // (elongated along Z into slots, slot_len_mult x the hole diameter in total length)
        for (x = [sx_l, sx_r], z = sz)
            hull() for (dz = [-slot_off, slot_off])
                translate([x, plate_in - ring_h - 1, z + dz])
                    ycyl(d=screw_clear, l=ring_h + plate_wall + 2, anchor=FRONT);

        // cable hole for the USB cable
        translate([cable_x, plate_in - 1, cable_z])
            ycyl(d=cable_d, l=plate_wall + 2, anchor=FRONT);

        // zip tie holes
        for (dz = zip_dzs)
            translate([zip_x, plate_in - 1, cable_z + dz])
                ycyl(d=zip_d, l=plate_wall + 2, anchor=FRONT);

        // ventilation holes through the print-back wall
        for (i = [0 : vent_cols - 1], j = [0 : vent_rows - 1])
            translate([(i - (vent_cols - 1)/2)*vent_pitch,
                       vent_y_mid + (j - (vent_rows - 1)/2)*vent_pitch,
                       out_h - wall - e])   // start at the wall's inner face so the back bosses aren't drilled
                zcyl(d=vent_d, l=wall + 1, anchor=BOTTOM, $fn=16);

        // threaded hole for the securing screw, through the boss and back plate
        translate([0, plate_in - mount_boss_h - 1, mount_z])
            threaded_rod(d=screw_d, l=mount_boss_h + plate_wall + 2, pitch=screw_pitch, internal=true,
                         $slop=thread_slop, anchor=BOTTOM, orient=BACK);
    }
}

// ---------- screw ----------
// slotted screw, head on Z=0 (print orientation), shank up +Z
module screw() {
    difference() {
        cyl(d=screw_head_d, l=screw_head_h, chamfer1=0.5, anchor=BOTTOM);
        cuboid([screw_head_d + 2, blade_w, 2*blade_depth]);   // straight blade slot
    }
    translate([0, 0, screw_head_h - e])
        threaded_rod(d=screw_d, l=screw_len + e, pitch=screw_pitch,
                     bevel1=false, bevel2=true, anchor=BOTTOM);
}

// ---------- base ----------
// everything the base and top half occupy: top block plus the taper behind it
module full_outer() {
    top_block();
    hull() {
        slab(top_w, out_h, out_r, top_depth - e, e, 0);
        slab(back_w, back_h, out_r, case_depth - e, e, 0);
    }
}

// seat for the top half: oversized everywhere except the bottom and rear faces,
// so the cut never leaves coplanar slivers against the base's outer hull
module seat_block()
    slab(top_w + 2, out_h + 1 + seat_gap, out_r + 1, -1, top_depth + seat_gap + 1, -seat_gap);

// rubber foot pockets: full-diameter pocket of foot_depth, then stepped 0.2mm layers that
// shrink the opening so each layer only bridges a small overhang
foot_d      = 8;
foot_depth  = 3;
foot_edge   = 6;      // gap between the pocket and the edge of the bottom (keeps the printed feet' discs inside the outline)
foot_layer  = 0.2;
// printed feet: a stud that fills the pocket on top of a wider disc for surface area
foot_fit_clear = 0.2;             // per-side clearance between stud and pocket
foot_stud_h    = foot_depth;      // stud height (fills the pocket)
foot_disc_d    = 14;              // disc diameter (radius < foot_edge + foot_d/2 so it never overhangs)
foot_disc_h    = 2;               // disc thickness
foot_steps  = [[1, 0.7], [0.7, 0.7], [0.35, 0.35]];   // opening half-size as a fraction of the radius, [x, y]
// bottom outline in world XY: front edge y=0, back edge y=back_y, widths at those edges
foot_front_x = top_w/2 - foot_edge - foot_d/2;
foot_back_x  = back_w/2 - foot_edge - foot_d/2;
foot_front_y = foot_edge + foot_d/2;
foot_back_y  = case_depth*cos(tilt) + back_h*sin(tilt) - foot_edge - foot_d/2;
foot_pos = [for (sx = [-1, 1]) each [[sx*foot_front_x, foot_front_y], [sx*foot_back_x, foot_back_y]]];

module foot_hole() {
    r = foot_d/2;
    translate([0, 0, -e]) linear_extrude(foot_depth + e) circle(d=foot_d);
    // 2D intersection inside the extrude keeps the 3D CSG tree flat so F5 preview works
    for (i = [0 : len(foot_steps) - 1])
        translate([0, 0, foot_depth + i*foot_layer - e])
            linear_extrude(foot_layer + e)
                intersection() {
                    circle(d=foot_d);
                    square([2*r*foot_steps[i][0], 2*r*foot_steps[i][1]], center=true);
                }
}

// printed foot, print orientation: disc on the bed (Z=0), stud up
module foot() {
    cyl(d=foot_disc_d, l=foot_disc_h, chamfer1=0.3, anchor=BOTTOM);
    translate([0, 0, foot_disc_h - e])
        cyl(d=foot_d - 2*foot_fit_clear, l=foot_stud_h + e, anchor=BOTTOM);
}

exit_ext = 30;   // how far the back bores continue past the tilted back face

// solid base: flat bottom, only the screw access and the cable path are hollow
module base() {
    difference() {
        // outer, filled down to Z=0 so the bottom is flat
        hull() {
            tilted() full_outer();
            linear_extrude(e) projection() tilted() full_outer();
        }

        // seat for the top half
        tilted() seat_block();

        // rubber foot pockets in the underside
        if (add_holes_for_feet)
            for (p = foot_pos) translate([p[0], p[1], 0]) foot_hole();

        if (add_speaker_cavity) {
            // speaker pocket, open underneath. The back of its ceiling breaks into the
            // floor of the screwdriver bore (accepted: small window, nothing rests there).
            translate([0, spk_front, -e])
                cuboid([spk_w + 2*spk_clear, spk_l + 2*spk_clear, spk_h + e], anchor=FRONT+BOTTOM);
            // flush recess for the speaker cover (plate + tabs), fully enclosed, 2mm of base in front
            translate([0, 0, -e]) linear_extrude(cover_thk + e) cover_recess_2d();
            // threaded holes for the cover screws, up from the recess floor
            for (sx = [-1, 1])
                translate([sx*tab_x, cover_cy, cover_thk - e])
                    threaded_rod(d=cscrew_d, l=cscrew_len + 1.5, pitch=cscrew_pitch, internal=true,
                                 $slop=thread_slop, anchor=BOTTOM);

            // speaker wire hole up into the cable slot
            translate([spk_wire_x, spk_wire_y, spk_h - e])
                zcyl(d=spk_wire_d, l=spk_wire_top - spk_h + e, anchor=BOTTOM);
        }

        // The hull fill below the tilted back face leaves a vertical back wall
        // behind it, so the bores run on past the tilted face by exit_ext.
        tilted() {
            y_seat = top_depth + seat_gap;

            // securing screw: clearance through the front wall,
            // then a wider screwdriver hole from the back
            translate([0, y_seat - 1, mount_z])
                ycyl(d=mount_clear, l=base_wall + 2, anchor=FRONT);
            translate([0, y_seat + base_wall, mount_z])
                ycyl(d=driver_d, l=case_depth + exit_ext - y_seat - base_wall, anchor=FRONT);

            // recesses for the screw heads on the top half's back face
            for (x = [sx_l, sx_r], z = sz)
                translate([x, y_seat - 1, z])
                    ycyl(d=head_cav_d, l=head_cav_depth + 1, anchor=FRONT);

            // oblong slot from the top half's cable hole across to the base's cable hole
            hull() for (x = [-cable_x, cable_x])
                translate([x, y_seat - 1, cable_z])
                    ycyl(d=cable_d, l=slot_depth + 1, anchor=FRONT);

            // cable path: from the base's (mirrored) cable hole down to the back face
            hull() {
                translate([-cable_x, y_seat + slot_depth - e, cable_z])   // starts at the slot floor, flush with the slot's left end
                    ycyl(d=cable_d, l=e, anchor=FRONT);
                translate([cable_exit_x, case_depth, cable_exit_z])
                    ycyl(d=cable_d, l=e, anchor=FRONT);
            }
            translate([cable_exit_x, case_depth, cable_exit_z])
                ycyl(d=cable_d, l=exit_ext, anchor=FRONT);
        }
    }
}

// ---------- speaker cover ----------
// rounded triangle tab on the +X side, pointing outward, centred on the origin
module tab_2d()
    offset(r=tab_round) offset(delta=-tab_round) regular_ngon(n=3, or=tab_r);

// plate outline plus both tabs, centred on X=0
module cover_outline_2d() {
    translate([0, cover_cy]) rect([cover_w, cover_l], rounding=cover_round);
    for (sx = [-1, 1])
        translate([sx*tab_x, cover_cy]) mirror([sx < 0 ? 1 : 0, 0]) tab_2d();
}

// recess in the base: the outline grown by the clearance
module cover_recess_2d() {
    offset(delta=cover_clear) cover_outline_2d();
}

// staggered sound hole centres over the pocket opening
module grille_2d() {
    row_pitch = grille_pitch*sqrt(3)/2;
    x_lim = spk_px - grille_pad - grille_d/2;
    y_lo  = spk_front + grille_pad + grille_d/2;
    y_hi  = spk_py1 - grille_pad - grille_d/2;
    rows  = floor((y_hi - y_lo)/row_pitch);
    for (j = [0 : rows]) {
        off = (j % 2)*grille_pitch/2;
        n   = floor(x_lim/grille_pitch) + 1;
        for (i = [-n : n]) {
            x = i*grille_pitch + off;
            if (abs(x) <= x_lim)
                translate([x, y_lo + j*row_pitch]) circle(d=grille_d, $fn=24);
        }
    }
}

// cover, print orientation: inner face on the bed (Z=0), outer face up with the countersinks
module cover() {
    difference() {
        linear_extrude(cover_thk) difference() {
            cover_outline_2d();
            grille_2d();
        }
        for (sx = [-1, 1])
            translate([sx*tab_x, cover_cy, -e])
                cyl(d1=cscrew_clear, d2=cscrew_head_d + 2*cscrew_cs, l=cover_thk + 2*e,
                    anchor=BOTTOM, $fn=32);
    }
}

// flat-head slotted screw, head on Z=0 (print orientation), shank up +Z
module cover_screw() {
    difference() {
        cyl(d1=cscrew_head_d, d2=cscrew_clear - 0.4, l=cscrew_head_h, anchor=BOTTOM, $fn=32);
        translate([0, 0, -e])   // blade slot in the visible (bed) face, 0.6 deep
            cuboid([cscrew_head_d + 2, 1.8, 0.6 + e], anchor=BOTTOM);
    }
    translate([0, 0, cscrew_head_h - e])
        threaded_rod(d=cscrew_d, l=cscrew_len + e, pitch=cscrew_pitch,
                     bevel1=false, bevel2=true, anchor=BOTTOM);
}

// ---------- output ----------
if (part == "cover")
    cover();
else if (part == "cover_screw")
    cover_screw();
else if (part == "top")
    translate([0, 0, top_depth]) rotate([-90, 0, 0]) top_half();   // back plate on the bed
else if (part == "base")
    base();
else if (part == "screw")
    screw();
else if (part == "feet")
    for (i = [0 : 3]) translate([(i - 1.5)*(foot_disc_d + 2), 0, 0]) foot();
else {
    // printed feet: stud up into the pocket, disc under the base
    if (add_holes_for_feet) color("red") for (p = foot_pos)
        translate([p[0], p[1], -foot_disc_h]) foot();
    color("gray") tilted() top_half();
    color("blue") base();
    // speaker cover: outer face down on Z=0, with its two screws (heads flush, shanks up)
    if (add_speaker_cavity) {
        color("green") translate([0, 0, cover_thk]) mirror([0, 0, 1]) cover();
        color("orange") for (sx = [-1, 1])
            translate([sx*tab_x, cover_cy, cover_thk]) mirror([0, 0, 1]) cover_screw();
    }
    // head seated against the back of the base wall, shank pointing forward (-Y)
    color("orange") tilted()
        translate([0, top_depth + seat_gap + base_wall + screw_head_h, mount_z])
            rotate([90, 0, 0]) screw();
}
