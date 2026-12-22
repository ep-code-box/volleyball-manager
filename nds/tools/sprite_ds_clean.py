"""DS 크기용 명암 정리 후보. 공통 색 번호를 사용하고 형태·접촉점은 유지한다."""
import numpy as np
from scipy import ndimage

# 상의·피부·머리·어두운 천·흰 장비 순서. 각 부위 안에서 명암 단계를 줄인다.
# 기존 후보의 피부 22번은 고정색, 어두운 천 27번은 머리색 교체 대상이었다.
POOLS = [[21, 25], [6, 15, 18], [24, 28], [29, 31], [2, 14, 19]]


def clean(rgb, alpha, parts, palette, protected):
    colors = np.zeros(parts.shape, np.uint8)
    for part, pool in enumerate(POOLS):
        mask = parts == part
        distance = ((rgb[mask, None, :] - palette[pool]) ** 2).sum(-1)
        colors[mask] = np.asarray(pool, np.uint8)[distance.argmin(1)]
    # 같은 부위 안의 작은 명암 점만 주변 색으로 정리한다. 얼굴·손과 부위 경계는 보존한다.
    interior = ndimage.minimum_filter(parts, 3) == ndimage.maximum_filter(parts, 3)
    original = colors.copy()
    for part, pool in enumerate(POOLS):
        counts = np.stack([ndimage.convolve((original == c).astype(np.int16), np.ones((3,3), np.int16), mode='constant') for c in pool])
        dominant = counts.argmax(0)
        for k, c in enumerate(pool):
            mask = (parts == part) & interior & ~protected & (counts[k] >= 7) & (dominant == k)
            colors[mask] = c
    # 점유 영역은 그대로 두고 반투명 가장자리를 또렷하게 한다.
    before = np.round(alpha / 255 * 7).astype(np.uint8)
    a = np.round(np.clip((alpha / 255 - 0.5) * 1.65 + 0.5, 0, 1) * 7).astype(np.uint8)
    a = np.where(before > 0, np.maximum(a, 1), 0).astype(np.uint8)
    assert np.array_equal(before > 0, a > 0)
    return colors, a
