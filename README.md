# FactoryArchitect

만들 품목과 분당 생산량을 고르면, 연결까지 끝난 공장을 건물째 지어 주는 [Satisfactory](https://www.satisfactorygame.com/) 모드입니다.

- 기계, 벨트, 전선, 건물을 한 번에 짓습니다.
- 재료는 소지품과 차원 저장소에서 정상적으로 소모되고, 해제한 건물과 레시피만 씁니다.
- 청사진을 해제하기 전에도 쓸 수 있습니다.

> 개발 중(alpha)입니다. 일부 기능은 아직 게임 안에서 확인하지 않았습니다 → [남은 확인 항목](https://github.com/hwanyu365/agentic-satisfactory-lab/issues/6)
> 쓰기 전에 세이브를 백업해 주세요.

## 지금 되는 것

| 구분 | 내용 |
| --- | --- |
| 품목 | 철판, 철 막대, 나사, 구리판, 전선, 케이블, 콘크리트, 강화 철판, 회전자, 고속 전선, 석영 수정, 이산화규소, 모듈식 프레임, 강철 빔, 강철 파이프, 고정자, 모터, 지능형 도금판, 다용도 골조, 자동 배선기 |
| 규모 | 한 층에 생산 줄 1~8개 (강화 철판, 회전자, 강철 품목, 부품 둘을 받는 품목은 1~4개, 모듈식 프레임은 1~2개), 1~3층 |
| 건물 스타일 | 창고, 강철, 유리, 콘크리트 |
| 건물 형태 | 박공, 외지붕, 톱니지붕, 솟을지붕, 평지붕, 나비지붕, 둥근지붕, 층진 지붕 |
| 랜드마크형 건물 | 마천루, 계단 피라미드, 성채, 쌍둥이 탑 |
| 장식 | 앞뒤 기둥, 입구 지붕, 품목 간판, 천장 조명 |
| 도로 | 시작점과 끝점을 골라 지음. 폭 8·16·24 m, 콘크리트·아스팔트, 경사로, 받침 기둥, 난간 |
| 철도 | 시작점과 끝점을 골라 노반과 선로를 지음. 단선·복선, 둥근 굽이, 경사로, 받침 기둥 |

- 마지막에 고른 공장은 게임을 다시 켜도 그대로 나옵니다.
- 원료 벨트와 외부 전력은 직접 연결합니다.
- 싱글플레이만 지원합니다.
- 화면은 한국어만 있습니다.

## 쓰는 법

1. F7 을 눌러 품목, 생산량, 건물을 고르고 "자리 잡기" 를 누릅니다.
2. 지을 곳을 조준해 자리를 정하고 왼쪽 버튼을 누릅니다.
3. 알림에 나온 원료 벨트와 전력을 연결합니다.

| 키 | 자리를 잡는 동안 하는 일 |
| --- | --- |
| 왼쪽 버튼 | 건설 |
| 오른쪽 버튼 | 선택 화면으로 돌아가기 |
| 휠, R | 90도 돌리기 |
| Ctrl | 누르는 동안 월드 전체 격자에 맞추기 |
| 방향키 | 자리를 고정하고 1 m 옮기기 (Shift 와 함께 누르면 8 m) |
| Page Up, Page Down | 자리를 고정하고 1 m 올리기, 내리기 (Shift 와 함께 누르면 4 m) |
| H | 자리 고정, 고정 풀기 |
| Esc, F7 | 취소 |

도로와 철도는 F7 화면 위쪽의 "도로 짓기" 와 "철도 짓기" 에서 모양을 고르고 "자리 잡기" 를 누른 뒤, 시작점과 끝점을 차례로 클릭합니다.

| 키 | 도로와 철도를 놓는 동안 하는 일 |
| --- | --- |
| 왼쪽 버튼 | 시작점 고르기, 끝점까지 짓기. 지은 뒤에는 끝에서 이어집니다 |
| 오른쪽 버튼 | 시작점 다시 고르기, 선택 화면으로 돌아가기 |
| R | 먼저 가는 방향 바꾸기 |
| Ctrl | 누르는 동안 월드 전체 격자에 맞추기 |
| Esc, F7 | 취소 |

## 설치

배포한 버전은 아직 없습니다. 아래 "빌드" 로 직접 만들어야 합니다.

## 빌드

핵심 로직은 게임과 언리얼 엔진 없이 빌드하고 시험합니다. Visual Studio C++ 빌드 도구가 필요합니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1
```

모드까지 빌드하려면 [모드 개발 환경](https://docs.ficsit.app/satisfactory-modding/latest/Development/BeginnersGuide/index.html)(SML 3.12, Unreal Engine 5.6.1-CSS)을 갖추고 위치를 한 번 알려 줍니다.

```powershell
git config satisfactory.engine D:/path/to/UnrealEngine-CSS
git config satisfactory.project D:/path/to/SatisfactoryModLoader/FactoryGame.uproject
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-mod.ps1 -Package
```

## 문서

- [기획서](docs/plan.md)
- [스펙 색인](docs/specification.md)
- [개발 절차](CLAUDE.md)
