"""NDS 축소 그림의 부위별 선명도 후보. 위치·크기·불투명 영역은 유지한다."""
import numpy as np
from scipy import ndimage


def sharpen(rgb, alpha, parts, amount=0.75):
    """피부·머리·옷끼리만 명암을 또렷하게 한다. 다른 부위의 색을 끌어오지 않는다."""
    result = rgb.copy()
    weight = alpha / 255.0
    for part in range(5):
        mask = parts == part
        w = weight * mask
        blurred_weight = ndimage.gaussian_filter(w, 0.6)
        for c in range(3):
            blurred = ndimage.gaussian_filter(rgb[..., c] * w, 0.6) / np.maximum(blurred_weight, 1e-6)
            detail = np.clip(rgb[..., c] - blurred, -18, 18)
            result[..., c][mask] = np.clip(rgb[..., c] + amount * detail, 0, 255)[mask]
    # 반투명 경계를 조금 좁힌다. 기존에 보이던 점은 남기고 새 점을 더하지 않는다.
    before = np.round(alpha / 255 * 7).astype(np.uint8)
    a = np.clip((alpha / 255 - 0.5) * (1 + 0.45 * amount) + 0.5, 0, 1)
    after = np.round(a * 7).astype(np.uint8)
    after = np.where(before > 0, np.maximum(after, 1), 0).astype(np.uint8)
    return result, after
