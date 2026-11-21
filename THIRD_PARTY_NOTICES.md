# 서드파티 고지 · 크레딧 & 라이선스 (Third-Party Notices)

본 게임(괴이현상연구회, 가제)은 아래 서드파티 에셋·엔진·툴을 사용한다.
각 항목의 라이선스 조건을 준수하며, 출시(Steam 등) 전 **각 라이선스 원문을 반드시 재확인**한다.

> ⚠️ 이 문서는 법률 자문이 아니라 **사용 에셋의 출처·라이선스 정리 및 크레딧 표기용**이다.
> 상업 배포 조건·크레딧 의무·수익 로열티 등은 각 제공처의 최신 약관을 직접 확인할 것.

## 사용 에셋 · 라이선스 표

| 에셋 / 툴 | 출처 · 제작자 | 라이선스(요지) | 크레딧 표기 | 상업 사용 | 재확인 포인트 |
|---|---|---|---|---|---|
| **Unreal Engine 5.7** | Epic Games | Unreal Engine EULA | ✅ 필수 | ✅ (매출 100만$ 초과분 5% 로열티) | 크레딧에 UE 저작권 문구 |
| **MetaHuman** (MH_leader 등) | Epic Games | MetaHuman 라이선스 | 권장 | ✅ (UE로 렌더되는 제품 내) | UE 렌더러 밖 사용·에셋 단독 판매 금지 |
| **Modular Victorian House** | Fab · ZhenyaChistovsky | Fab 표준 라이선스 | 대개 불필요 | ✅ (완성품에 포함 배포 O, 원본 재배포 X) | 상품 페이지 라이선스 확인 |
| **Survivor Outfit for MetaHuman** | Fab | Fab 표준 라이선스 | 대개 불필요 | ✅ | 상품 페이지 확인 |
| **Tileable Forest Road** | Fab | Fab 표준 라이선스 | 대개 불필요 | ✅ | 상품 페이지 확인 |
| **사운드 33종** | Sonniss GDC Game Audio Bundle | 로열티 프리(GDC 번들) | 불필요 | ✅ (제품에 사용 O, 사운드 단독 재판매 X) | 번들 동봉 라이선스 txt |
| **애니메이션** (Nervously Look Around, Driving, Entering Car, Removing Driver, Standing Using Touchscreen Tablet, Texting And Walking 등) | Adobe **Mixamo** | 로열티 프리 | 불필요 | ✅ (프로젝트 내 사용) | Adobe/Mixamo 약관 |
| **귀신 3D 모델** (Tattered Apparition) | **Meshy AI** 생성 | 생성 콘텐츠 — 플랜별 상이 | 플랜 따라 상이 | ⚠️ **플랜 확인 필수** | 무료 플랜은 상업 제한/CC-BY일 수 있음 → 유료 플랜 상업권 확인 |
| **나눔명조 (NanumMyeongjo) 폰트** — 메인 메뉴 | NAVER (NHN Corporation), Google Fonts 배포본 | SIL Open Font License 1.1 | 라이선스 전문 동봉 | ✅ (게임에 포함 배포 O, 폰트 단독 판매 X) | 배포물에 OFL 전문 포함, 폰트 이름을 바꿔 수정본 배포 시 'Nanum' 이름 사용 금지 |

## ⚠️ 특히 확인할 것

- **Meshy AI (귀신 모델)** — 가장 중요. **무료 플랜 생성물은 상업 사용이 제한되거나 출처 표기(CC-BY) 의무**가 있을 수 있다. Steam 상업 출시하려면 **유료 플랜의 상업 라이선스로 생성/재생성**했는지 확인. 애매하면 커스텀 모델로 교체.
- **Fab 에셋 3종** — "완성된 게임에 포함해 배포"는 OK지만 **원본 에셋 파일 재배포는 금지**. (그래서 이 리포에도 안 올리고 gitignore 처리함 → `대용량파일관리.md`)
- **Sonniss** — 번들에 동봉된 라이선스 문서(각 폴더/루트의 txt)를 보관. 사운드 자체를 라이브러리로 되파는 것만 금지.
- **Unreal Engine** — 크레딧에 저작권 문구 필수(아래).

## 인게임 크레딧 화면용 문구 (복붙용)

```
── CREDITS ──

Made with Unreal Engine
Unreal® Engine, Copyright 1998–2025, Epic Games, Inc. All rights reserved.
Character rig: MetaHuman (Epic Games)

Environment & Assets (Fab Marketplace)
  Modular Victorian House — ZhenyaChistovsky
  Survivor Outfit for MetaHuman
  Tileable Forest Road

Animations — Adobe Mixamo

Sound Effects & Ambience — Sonniss GDC Game Audio Bundle

3D Model (Apparition) — created with Meshy AI

Font — NanumMyeongjo, Copyright (c) 2010 NHN Corporation, SIL Open Font License 1.1
```

## 출시 전 체크리스트

- [ ] Meshy 귀신 모델의 상업 라이선스 확정 (유료 플랜 생성 여부 / 아니면 교체)
- [ ] Fab 에셋 3종 상품 페이지 라이선스 재확인 (표기 의무 유무)
- [ ] Sonniss 번들 라이선스 txt 보관 및 조건 확인
- [ ] Mixamo/Adobe 약관 확인
- [ ] UE 크레딧 문구 인게임 반영
- [ ] 나눔명조 OFL 전문(`Horror_Game/Content/UI/MainMenu/Fonts/OFL.txt`)을 배포 폴더에 함께 넣기
- [ ] 새 서드파티 에셋 추가 시 이 문서에 한 줄 추가
