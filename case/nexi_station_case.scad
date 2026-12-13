// Корпус «Станции Nexi» — плата ES3C28P (ESP32-S3, экран 2.8"), два динамика Ø50 по бокам.
// Без винтов: передняя панель защёлкивается в корпус, плата сидит на штырьках панели
// (кончики штырьков можно чуть оплавить паяльником), динамики — в кольцах на боковых стенках.
//
// Форма — как на эскизе: сбоку трапеция, экран смотрит вперёд с наклоном назад, сетки динамиков по бокам.
// Печать: панель — лицом вниз; корпус — на задней стенке (большая плоская сторона вниз). Поддержки не нужны.
//
// part = "body" | "panel" | "both" (собранный вид) | "exploded"

part = "both";

$fn = 56;
eps = 0.01;

// ---------------- общие размеры (мм)
W    = 70;      // ширина снаружи
Lf   = 105;     // длина передней (наклонной) грани
tilt = 21;      // наклон экрана назад, градусы
Dt   = 38;      // глубина сверху
wall = 2.4;     // стенки
tp   = 2.4;     // толщина передней панели
clr  = 0.25;    // зазор посадки панели

H  = Lf * cos(tilt);
Db = Lf * sin(tilt) + Dt;   // глубина снизу
s = sin(tilt); c = cos(tilt);

// ---------------- плата ES3C28P (по чертежу lcdwiki + замеры)
pcbL = 86; pcbW = 50; pcbT = 1.6;
glassL = 69.2; glassW = 50; glassT = 4.0;     // стекло+матрица перед платой (замер 4 мм)
holeDX = 42; holeDY = 78; holeD = 3.2;         // отверстия платы
pcbV0 = 18;                                    // нижний край платы по наклонной (снизу место под угловой USB-C)
vaW = 43.6; vaTop = 2.8; vaBot = 7.9;          // видимая область: от верхнего/нижнего края стекла
micU = 14.8; micFromTop = 4.2;                 // микрофон: от центра вправо и от верхнего края платы

// ---------------- динамики Ø50 × 20 (по одному на каждой боковой стенке)
spkD = 50; spkY = 47; spkZ = 29;
ringH = 4; ringWall = 1.8; spkClr = 0.4;

// ---------------- гнездо USB-C удлинителя в задней стенке
usbZ = 10;
usbShellW = 9.4; usbShellH = 3.8;     // металл (8.9 × 3.2 + зазор)
usbBodyW  = 10.3; usbBodyH = 5.3;     // пластиковый корпус гнезда: замер 10 × 5 + зазор
usbSleeveL = 9;

// ---------------- защёлки
tabW = 12; tabT = 1.4; tabL = 10; bump = 0.8;
tabV = [20, 88];

// ======================================================================
// мир: x — ширина, y — вглубь (назад), z — вверх. Нижний передний край — (y=0, z=0).
// локальные координаты передней грани: u = x, v — вверх по наклонной, t — наружу (t<0 — внутрь корпуса)
module F() multmatrix([[1,0,0,0],[0,s,-c,0],[0,c,s,0],[0,0,0,1]]) children();

module prism(pts, w) rotate([90,0,90]) linear_extrude(height = w, center = true) polygon(pts);

outerP = [[0,0],[Db,0],[Db,H],[Db-Dt,H]];
function cavP(k) = [[-80,wall+k],[Db-wall-k,wall+k],[Db-wall-k,H-wall-k],[-80,H-wall-k]];
module cavity(k=0) prism(cavP(k), W - 2*wall - 2*k);

// ======================================================================
module body() {
    difference() {
        union() {
            difference() {
                prism(outerP, W);
                F() translate([-W, -50, -tp]) cube([2*W, 300, 100]);   // спереди — место панели
                cavity();
            }
            // кольца динамиков на внутренней стороне боковых стенок
            for (m = [0,1]) mirror([m,0,0])
                translate([W/2 - wall - ringH + eps, spkY, spkZ]) rotate([0,90,0])
                    difference() {
                        cylinder(h = ringH, d = spkD + spkClr + 2*ringWall);
                        translate([0,0,-1]) cylinder(h = ringH + 2, d = spkD + spkClr);
                    }
            // гильза под гнездо USB-C
            translate([0, Db - wall - usbSleeveL + eps, usbZ])
                rotate([-90,0,0]) linear_extrude(usbSleeveL)
                    difference() {
                        square([usbBodyW + 3.2, usbBodyH + 3.2], center = true);
                        square([usbBodyW, usbBodyH], center = true);
                    }
        }
        // сетки динамиков
        for (m = [0,1]) mirror([m,0,0]) grille();
        // окно под металл USB-C
        translate([0, Db - wall - 1, usbZ]) rotate([-90,0,0])
            linear_extrude(wall + 2) rrect(usbShellW, usbShellH, 1.2);
        // пазы под защёлки панели
        for (m = [0,1]) mirror([m,0,0]) for (v = tabV)
            F() translate([W/2 - wall - eps, v - (tabW + 2)/2, -tp - tabL + 0.3]) cube([1.0, tabW + 2, 2.8]);
    }
}

module grille() {
    pitch = 4.2; r = 19;
    for (i = [-6:6]) for (j = [-6:6]) {
        a = i * pitch + (j % 2) * pitch / 2;
        b = j * pitch * 0.866;
        if (a*a + b*b <= r*r)
            translate([W/2 - wall - 1, spkY + a, spkZ + b]) rotate([0,90,0]) cylinder(h = wall + 2, d = 2.4, $fn = 16);
    }
}

module rrect(w, h, r) offset(r) square([w - 2*r, h - 2*r], center = true);

// ======================================================================
glassV0 = pcbV0 + (pcbL - glassL)/2;
vaV0 = glassV0 + vaBot; vaV1 = glassV0 + glassL - vaTop;

module panel() {
    difference() {
        union() {
            // лицевая пластина
            intersection() {
                prism(outerP, W);
                F() translate([-W, -50, -tp]) cube([2*W, 300, tp]);
            }
            // бортик сверху и снизу — центрирует панель в проёме
            intersection() {
                F() translate([-W, -50, -tp - 4]) cube([2*W, 300, 4 + eps]);
                difference() { cavity(clr); cavity(clr + 1.6); }
                translate([-(W/2 - wall - clr - 1.6), -50, -50]) cube([W - 2*wall - 2*clr - 3.2, 300, 300]);
            }
            F() {
                // защёлки по бокам
                for (m = [0,1]) mirror([m,0,0]) for (v = tabV) tab(v);
                // рамка, в которую ложится стекло (снизу разрыв под шлейф экрана)
                difference() {
                    translate([-glassW/2 - 0.3 - 1.2, glassV0 - 0.3 - 1.2, -tp - 3.2]) cube([glassW + 0.6 + 2.4, glassL + 0.6 + 2.4, 3.2 + eps]);
                    translate([-glassW/2 - 0.3, glassV0 - 0.3, -tp - 5]) cube([glassW + 0.6, glassL + 0.6, 10]);
                    translate([-16, glassV0 - 5, -tp - 5]) cube([32, 6, 10]);
                }
                // стойки и штырьки под отверстия платы
                for (x = [-holeDX/2, holeDX/2]) for (y = [pcbV0 + 4, pcbV0 + pcbL - 4]) {
                    translate([x, y, -tp - glassT]) cylinder(h = glassT + eps, d = 5.2);
                    translate([x, y, -tp - glassT - pcbT - 1.6]) cylinder(h = pcbT + 1.6 + eps, d = 2.9);
                    translate([x, y, -tp - glassT - pcbT - 1.6]) cylinder(h = 0.6, d1 = 2.2, d2 = 2.9);
                }
                // трубочка к микрофону — чтобы звук шёл в микрофон, а не гулял внутри
                translate([micU, pcbV0 + pcbL - micFromTop, -tp - glassT + 0.1]) cylinder(h = glassT - 0.1 + eps, d = 4.4);
            }
        }
        F() {
            // окно экрана с фаской снаружи
            hull() {
                translate([-vaW/2 - 1, vaV0 - 1, -tp - 1]) cube([vaW + 2, vaV1 - vaV0 + 2, eps]);
                translate([-vaW/2 - 1, vaV0 - 1, -1]) cube([vaW + 2, vaV1 - vaV0 + 2, eps]);
                translate([-vaW/2 - 2, vaV0 - 2, 0]) cube([vaW + 4, vaV1 - vaV0 + 4, 1]);
            }
            // микрофон
            translate([micU, pcbV0 + pcbL - micFromTop, -tp - glassT - 1]) cylinder(h = 20, d = 1.8, $fn = 16);
            translate([micU, pcbV0 + pcbL - micFromTop, -tp - glassT - 1]) cylinder(h = glassT + 1 - 0.6, d = 2.4, $fn = 16);
        }
    }
}

module tab(v) {
    x0 = W/2 - wall - clr;
    translate([x0 - tabT, v - tabW/2, -tp - tabL]) cube([tabT, tabW, tabL + eps]);
    // зубчик: скос со стороны вставки, ровный упор со стороны панели
    hull() {
        translate([x0 - eps, v - tabW/2, -tp - tabL + 2.8]) cube([bump, tabW, eps]);
        translate([x0 - eps, v - tabW/2, -tp - tabL + 0.6]) cube([eps, tabW, eps]);
        translate([x0 - eps, v - tabW/2, -tp - tabL + 2.8]) cube([eps, tabW, eps]);
    }
}

// ======================================================================
module Finv() multmatrix([[1,0,0,0],[0,s,c,0],[0,-c,s,0],[0,0,0,1]]) children();

// для печати: корпус — задней стенкой на столе, панель — лицом на столе
if (part == "body") translate([0,0,Db]) rotate([-90,0,0]) body();
else if (part == "panel") rotate([0,180,0]) Finv() panel();
else if (part == "both") { color("#2b2440") body(); color("#8f77ff") panel(); }
else if (part == "exploded") { color("#2b2440") body(); color("#8f77ff") F() translate([0, 0, 25]) multmatrix([[1,0,0,0],[0,s,c,0],[0,-c,s,0],[0,0,0,1]]) panel(); }
