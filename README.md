# 괴이현상연구회 (가제) · Horror-game

1인칭 심리 공포 게임 · Unreal Engine 5.7 · PC / Steam · 1인 개발 · 목표 플레이 20~30분

> 환경 분석기로 주파수를 측정하며 괴담을 **반증**하려는 대학 조사 동아리.
> 주파수가 **96Hz → ERROR**로 하강할수록 익숙한 세계가 조금씩 어긋나고,
> 결국 산속 양관(洋館) 흉가에서 현실이 무너진다.

## 핵심 컨셉 (5대 기둥)

1. **환경 분석기** — 세계와 상호작용하는 유일한 도구. [측정]·[촬영] 2버튼(저주파만)
2. **주파수 시스템** — 96→72→54→41→33→24→20→18.98→ERROR, 게임을 관통하는 마스터 타임라인
3. **조사(검증)** — 재고 → 찍어두고 → 달라진 걸 눈으로 직접 찾는다(사진 전/후 비교)
4. **대학 괴담 조사 동아리** — 괴이현상연구회. 주인공 박도현 + 한승헌(회장)·이서현·박민정
5. **현실 → 비현실 붕괴** — 주파수 하강에 연동해 공간·규칙이 무너진다

## 리포지토리 구조

```
Horror-game/
├─ Horror_Game/              # Unreal Engine 5.7.4 프로젝트
│  ├─ Horror_Game.uproject
│  ├─ Config/  Content/  Source/
│  └─ (Binaries·Saved·Intermediate·DerivedDataCache 는 .gitignore 처리)
└─ 괴이현상연구회(미정)/       # 기획·아트 자료
   ├─ GDD/                   # 게임 기획서 24개 문서(.docx)
   ├─ Animation/             # 캐릭터 애니메이션 소스(.fbx)
   ├─ 컨셉 이미지/            # 캐릭터·귀신 컨셉 아트(.png)
   ├─ 괴이현상연구회_사운드목록.xlsx      # 사운드 애셋 목록
   └─ 괴이현상연구회_애니메이션목록.xlsx  # 애니메이션 목록
```

## 개발 환경 세팅

**Git LFS 필수.** 클론 전에 한 번만:

```bash
git lfs install
```

`.uasset` · `.umap` · 텍스처 · 오디오 · `.fbx` · 문서(`.docx`/`.xlsx`) 등 바이너리는
모두 LFS로 관리된다(`.gitattributes` 참조). LFS 없이 클론하면 에셋이 포인터 파일로만 받아진다.

- **엔진**: Unreal Engine **5.7** (`.uproject`의 EngineAssociation)
- **커밋 대상**: `*.uproject` · `Config/` · `Content/`(World Partition의 `__ExternalActors__`/`__ExternalObjects__` 포함) · `Source/` · 기획 자료
- **커밋 제외**: `Binaries/` `Build/` `DerivedDataCache/` `Intermediate/` `Saved/` 및 IDE·컴파일 산출물 (엔진이 재생성)

## 사용 에셋

- **Modular Victorian House** (Fab) — 양관 흉가 레벨 골격. 상세 매핑은 GDD 부록 D 참조.
- 캐릭터·애니메이션은 Mixamo·Fab 마켓 리타깃 + 최소 커스텀 (애니메이션 목록 참조).

## 상태

개발 초기 (프로토타입 이전). 기획서·컨셉 아트·에셋 목록 정리 단계.
