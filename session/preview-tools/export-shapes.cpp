// Writes reference/material-shapes.json from the m3shapes C++ core. Needs only QtCore headers (QtNumeric). From the repo root:
//   g++ -std=c++20 -O1 -Ireference/m3shapes/include -I/usr/include/qt6 -I/usr/include/qt6/QtCore session/preview-tools/export-shapes.cpp \
//     reference/m3shapes/src/{core,morph,shapes}/*.cpp -lQt6Core -o /tmp/export-shapes && /tmp/export-shapes > reference/material-shapes.json
#include <cmath>
#include <cstdio>
#include <vector>
#include <m3shapes/shapes/materialshapes.hpp>
int main() {
    const char* names[] = {"Circle","Square","Slanted","Arch","Fan","Arrow","SemiCircle","Oval","Pill","Triangle","Diamond","ClamShell","Pentagon","Gem","Sunny","VerySunny","Cookie4Sided","Cookie6Sided","Cookie7Sided","Cookie9Sided","Cookie12Sided","Ghostish","Clover4Leaf","Clover8Leaf","Burst","SoftBurst","Boom","SoftBoom","Flower","Puffy","PuffyDiamond","PixelCircle","PixelTriangle","Bun","Heart"};
    printf("{\n  \"about\": \"Material 3 Expressive shapes, from reference/m3shapes. path = exact outline as an SVG path in a 1x1 box. radii = distance from (0.5,0.5) to the outline every 3 degrees, clockwise from 12 o'clock.\",\n  \"shapes\": {\n");
    for (int i = 0; i < 35; ++i) {
        auto s = m3shapes::MaterialShapes::getShape(static_cast<m3shapes::MaterialShapes::ShapeType>(i));
        std::vector<std::pair<double,double>> p;
        const auto& c = s.cubics();
        printf("    \"%s\": {\"path\": \"M%.4g %.4g", names[i], double(c[0].anchor0X()), double(c[0].anchor0Y()));
        for (const auto& q : c) {
            double a[8] = {q.anchor0X(),q.anchor0Y(),q.control0X(),q.control0Y(),q.control1X(),q.control1Y(),q.anchor1X(),q.anchor1Y()};
            printf("C%.4g %.4g %.4g %.4g %.4g %.4g", a[2],a[3],a[4],a[5],a[6],a[7]);
            for (int k = 0; k < 24; ++k) { double t=k/24.0,u=1-t,w0=u*u*u,w1=3*u*u*t,w2=3*u*t*t,w3=t*t*t;
                p.push_back({w0*a[0]+w1*a[2]+w2*a[4]+w3*a[6], w0*a[1]+w1*a[3]+w2*a[5]+w3*a[7]}); }
        }
        printf("Z\", \"radii\": [");
        for (int d = 0; d < 360; d += 3) {
            double r = d*M_PI/180, dx = std::sin(r), dy = -std::cos(r), best = 0;
            for (size_t k = 0; k < p.size(); ++k) {
                auto [x1,y1] = p[k]; auto [x2,y2] = p[(k+1)%p.size()];
                x1-=.5; y1-=.5; x2-=.5; y2-=.5;
                double ex=x2-x1, ey=y2-y1, det = dx*-ey + ex*dy;
                if (std::fabs(det) < 1e-12) continue;
                double t = (x1*-ey + ex*y1)/det, v = (dx*y1 - dy*x1)/det;
                if (t >= 0 && v >= -1e-9 && v <= 1+1e-9 && t > best) best = t;
            }
            printf("%s%.4g", d ? "," : "", best);
        }
        printf("]}%s\n", i < 34 ? "," : "");
    }
    printf("  }\n}\n");
}
