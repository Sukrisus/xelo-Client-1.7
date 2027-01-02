#pragma once

#include <cmath>
#include <cstddef>

namespace xelo::handedness {

// Column-major 4x4 matrix, matching glm::mat4 and the game's MatrixStack.
struct Mat4 {
    float values[16];
};

struct MatrixBase {
    Mat4 matrix{};
    Mat4 inverse{};
    bool valid = false;
};

inline Mat4 identityMatrix() {
    Mat4 result{};
    result.values[0] = 1.0f;
    result.values[5] = 1.0f;
    result.values[10] = 1.0f;
    result.values[15] = 1.0f;
    return result;
}

inline bool finiteMatrix(const Mat4& matrix) {
    for (float value : matrix.values) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

inline Mat4 multiplyMatrices(const Mat4& left, const Mat4& right) {
    Mat4 result{};
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            double value = 0.0;
            for (std::size_t k = 0; k < 4; ++k) {
                value += static_cast<double>(left.values[k * 4 + row])
                        * static_cast<double>(right.values[column * 4 + k]);
            }
            result.values[column * 4 + row] = static_cast<float>(value);
        }
    }
    return result;
}

inline bool inverseMatrix(const Mat4& matrix, Mat4& inverse) {
    double augmented[4][8]{};
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            augmented[row][column] = matrix.values[column * 4 + row];
        }
        augmented[row][row + 4] = 1.0;
    }

    for (std::size_t column = 0; column < 4; ++column) {
        std::size_t pivot = column;
        for (std::size_t row = column + 1; row < 4; ++row) {
            if (std::fabs(augmented[row][column])
                    > std::fabs(augmented[pivot][column])) {
                pivot = row;
            }
        }
        if (std::fabs(augmented[pivot][column]) < 0.000000000001) return false;
        if (pivot != column) {
            for (std::size_t k = 0; k < 8; ++k) {
                double temporary = augmented[column][k];
                augmented[column][k] = augmented[pivot][k];
                augmented[pivot][k] = temporary;
            }
        }

        const double divisor = augmented[column][column];
        for (std::size_t k = 0; k < 8; ++k) augmented[column][k] /= divisor;
        for (std::size_t row = 0; row < 4; ++row) {
            if (row == column) continue;
            const double factor = augmented[row][column];
            for (std::size_t k = 0; k < 8; ++k) {
                augmented[row][k] -= factor * augmented[column][k];
            }
        }
    }

    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            inverse.values[column * 4 + row] =
                    static_cast<float>(augmented[row][column + 4]);
        }
    }
    return finiteMatrix(inverse);
}

// Reflect an affine transform in its local X axis. This is the item/hand
// reflection used by the supplied View Model reference, not a world-camera
// reflection (which would also move the camera itself).
inline void mirrorAffineX(Mat4& matrix) {
    constexpr float signs[3] = {-1.0f, 1.0f, 1.0f};
    for (std::size_t column = 0; column < 3; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            matrix.values[column * 4 + row] *= signs[column] * signs[row];
        }
    }
    matrix.values[12] = -matrix.values[12];
}

inline bool mirrorItemTransform(Mat4& matrix, const MatrixBase& base) {
    if (!base.valid) return false;
    Mat4 local = multiplyMatrices(base.inverse, matrix);
    if (!finiteMatrix(local)) return false;
    mirrorAffineX(local);
    Mat4 rebuilt = multiplyMatrices(base.matrix, local);
    if (!finiteMatrix(rebuilt)) return false;
    matrix = rebuilt;
    return true;
}

inline bool mirrorFirstPersonArm(Mat4& matrix, const MatrixBase& base) {
    if (!base.valid) return false;
    Mat4 local = multiplyMatrices(base.inverse, matrix);
    if (!finiteMatrix(local)) return false;
    Mat4 reflection = identityMatrix();
    reflection.values[0] = -1.0f;
    local = multiplyMatrices(reflection, local);
    Mat4 rebuilt = multiplyMatrices(base.matrix, local);
    if (!finiteMatrix(rebuilt)) return false;
    matrix = rebuilt;
    return true;
}

inline bool swapItemHandTransform(Mat4& matrix, const MatrixBase& cameraBase,
        const MatrixBase& itemBase, bool mirrorItemLocal) {
    if (!cameraBase.valid || !itemBase.valid) return false;
    Mat4 handLocal = multiplyMatrices(cameraBase.inverse, itemBase.matrix);
    Mat4 itemLocal = multiplyMatrices(itemBase.inverse, matrix);
    if (!finiteMatrix(handLocal) || !finiteMatrix(itemLocal)) return false;

    mirrorAffineX(handLocal);
    if (mirrorItemLocal) mirrorAffineX(itemLocal);
    Mat4 rebuilt = multiplyMatrices(
            multiplyMatrices(cameraBase.matrix, handLocal), itemLocal);
    if (!finiteMatrix(rebuilt)) return false;
    matrix = rebuilt;
    return true;
}

inline bool swapItemPoseFallback(Mat4& matrix, const MatrixBase& cameraBase) {
    if (!cameraBase.valid) return false;
    Mat4 local = multiplyMatrices(cameraBase.inverse, matrix);
    if (!finiteMatrix(local)) return false;
    mirrorAffineX(local);
    Mat4 rebuilt = multiplyMatrices(cameraBase.matrix, local);
    if (!finiteMatrix(rebuilt)) return false;
    matrix = rebuilt;
    return true;
}

inline bool swapItemPositionFallback(Mat4& matrix, const MatrixBase& cameraBase) {
    if (!cameraBase.valid) return false;
    Mat4 local = multiplyMatrices(cameraBase.inverse, matrix);
    if (!finiteMatrix(local)) return false;
    local.values[12] = -local.values[12];
    Mat4 rebuilt = multiplyMatrices(cameraBase.matrix, local);
    if (!finiteMatrix(rebuilt)) return false;
    matrix = rebuilt;
    return true;
}

// glm::rotate(matrix, 180 degrees, Z) post-multiplies a local Z rotation.
inline void rotateZ180(Mat4& matrix) {
    Mat4 rotation = identityMatrix();
    rotation.values[0] = -1.0f;
    rotation.values[5] = -1.0f;
    matrix = multiplyMatrices(matrix, rotation);
}

} // namespace xelo::handedness
