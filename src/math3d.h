#pragma once
#include <cmath>


struct Vec3 {
    float x, y, z;
};

struct Mat4 {
    float m[16]; 
    float operator[](int i) const { return m[i]; }
};

inline Mat4 MatIdentity() {
    Mat4 r{};
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1;
    return r;
}

inline Mat4 MatMul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[row * 4 + k] * b.m[k * 4 + col];
            r.m[row * 4 + col] = s;
        }
    return r;
}

inline Mat4 MatTranslation(float x, float y, float z) {
    Mat4 r = MatIdentity();
    r.m[3] = x; r.m[7] = y; r.m[11] = z;
    return r;
}

inline Mat4 MatScale(float x, float y, float z) {
    Mat4 r{};
    r.m[0] = x; r.m[5] = y; r.m[10] = z; r.m[15] = 1;
    return r;
}


inline Mat4 MatRotationX(float a) {
    Mat4 r = MatIdentity();
    float c = std::cos(a), s = std::sin(a);
    r.m[5] = c;  r.m[6] = -s;
    r.m[9] = s;  r.m[10] = c;
    return r;
}


inline Mat4 MatRotationY(float a) {
    Mat4 r = MatIdentity();
    float c = std::cos(a), s = std::sin(a);
    r.m[0] = c;  r.m[2] = s;
    r.m[8] = -s; r.m[10] = c;
    return r;
}

inline Mat4 MatRotationZ(float a) {
    Mat4 r = MatIdentity();
    float c = std::cos(a), s = std::sin(a);
    r.m[0] = c;  r.m[1] = -s;
    r.m[4] = s;  r.m[5] = c;
    return r;
}

inline Vec3 MatTransformPoint(const Mat4& m, float x, float y, float z) {
    return {
        m.m[0] * x + m.m[1] * y + m.m[2] * z + m.m[3],
        m.m[4] * x + m.m[5] * y + m.m[6] * z + m.m[7],
        m.m[8] * x + m.m[9] * y + m.m[10] * z + m.m[11],
    };
}


inline void MatTransformPoint4(const Mat4& m, float x, float y, float z, float out[4]) {
    out[0] = m.m[0] * x + m.m[1] * y + m.m[2] * z + m.m[3];
    out[1] = m.m[4] * x + m.m[5] * y + m.m[6] * z + m.m[7];
    out[2] = m.m[8] * x + m.m[9] * y + m.m[10] * z + m.m[11];
    out[3] = m.m[12] * x + m.m[13] * y + m.m[14] * z + m.m[15];
}



inline Mat4 MatPerspectiveFovRH(float fovY, float aspect, float zn, float zf) {
    Mat4 r{};
    float ys = 1.0f / std::tan(fovY * 0.5f);
    r.m[0] = ys / aspect; r.m[5] = ys;
    r.m[10] = zf / (zn - zf);
    r.m[11] = zn * zf / (zn - zf);
    r.m[14] = -1.0f;
    return r;
}


inline Mat4 MatLookAtRH(float ex, float ey, float ez,
                        float tx, float ty, float tz,
                        float ux, float uy, float uz) {
    float zx = ex - tx, zy = ey - ty, zz = ez - tz;
    float zl = std::sqrt(zx * zx + zy * zy + zz * zz);
    if (zl < 1e-6f) zl = 1.0f;
    zx /= zl; zy /= zl; zz /= zl;
    float xx = uy * zz - uz * zy, xy = uz * zx - ux * zz, xz = ux * zy - uy * zx;
    float xl = std::sqrt(xx * xx + xy * xy + xz * xz);
    if (xl < 1e-6f) xl = 1.0f;
    xx /= xl; xy /= xl; xz /= xl;
    float yx = zy * xz - zz * xy, yy = zz * xx - zx * xz, yz = zx * xy - zy * xx;
    Mat4 r{};
    r.m[0] = xx; r.m[1] = xy; r.m[2] = xz;
    r.m[3] = -(xx * ex + xy * ey + xz * ez);
    r.m[4] = yx; r.m[5] = yy; r.m[6] = yz;
    r.m[7] = -(yx * ex + yy * ey + yz * ez);
    r.m[8] = zx; r.m[9] = zy; r.m[10] = zz;
    r.m[11] = -(zx * ex + zy * ey + zz * ez);
    r.m[15] = 1.0f;
    return r;
}



inline Mat4 MatPerspectiveFovLH(float fovY, float aspect, float zn, float zf) {
    Mat4 r{};
    float ys = 1.0f / std::tan(fovY * 0.5f);
    r.m[0] = ys / aspect; r.m[5] = ys;
    r.m[10] = zf / (zf - zn);
    r.m[11] = -zn * zf / (zf - zn);
    r.m[14] = 1.0f;
    return r;
}



inline Mat4 MatLookAtLH(float ex, float ey, float ez,
                        float tx, float ty, float tz,
                        float ux, float uy, float uz) {
    float zx = tx - ex, zy = ty - ey, zz = tz - ez;
    float zl = std::sqrt(zx * zx + zy * zy + zz * zz);
    if (zl < 1e-6f) zl = 1.0f;
    zx /= zl; zy /= zl; zz /= zl;
    float xx = uy * zz - uz * zy, xy = uz * zx - ux * zz, xz = ux * zy - uy * zx;
    float xl = std::sqrt(xx * xx + xy * xy + xz * xz);
    if (xl < 1e-6f) xl = 1.0f;
    xx /= xl; xy /= xl; xz /= xl;
    float yx = zy * xz - zz * xy, yy = zz * xx - zx * xz, yz = zx * xy - zy * xx;
    Mat4 r{};
    r.m[0] = xx; r.m[1] = xy; r.m[2] = xz;
    r.m[3] = -(xx * ex + xy * ey + xz * ez);
    r.m[4] = yx; r.m[5] = yy; r.m[6] = yz;
    r.m[7] = -(yx * ex + yy * ey + yz * ez);
    r.m[8] = zx; r.m[9] = zy; r.m[10] = zz;
    r.m[11] = -(zx * ex + zy * ey + zz * ez);
    r.m[15] = 1.0f;
    return r;
}
