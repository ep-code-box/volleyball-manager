"""전체 동작의 기본 몸체와 정지 머리 부품만 필수 생성으로 고른다."""
def core_jobs(plan):
    return [j['id'] for j in plan['jobs'] if j['kind'] in ('reference','body','cheer','hifive') or
            (j['kind']=='hair' and j['id'].endswith('/front_rest')) or
            (j['kind']=='hair' and j['id'].endswith('/back_rest'))]
