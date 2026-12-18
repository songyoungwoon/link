# Experimental vehicle-v1 · 부품으로 구성하는 자동차

`vehicle-v1`은 LINK의 Element·Script·Style 세계에서 부품별 자동차를 조립하고, 브라우저의 연속 입력으로 주행·제동·충돌을 시험하는 선택 확장입니다. 초기 구현은 **평면 주행을 위한 실시간 역학 근사 모델**입니다. 자동차 구조 해석이나 실제 차량 인증에 사용하는 시뮬레이터로 검증된 구현은 아닙니다.

이 확장은 월드의 렌더링과 차량의 계산을 분리합니다. Element는 차체와 부품을 표현하고, Component의 `config`는 질량·구동력·타이어·충돌 속성을 선언하며, Script는 계기판과 조작 패널을 연결합니다. 기존 월드는 확장을 선언하지 않으면 영향을 받지 않습니다.

## 월드 선언과 단위

`world.link`의 `extensions`에 `"vehicle-v1"`을 추가합니다. GLB로 부품을 표시하면 `models-v1`, 고급 조명은 `lighting-v1`을 함께 선언합니다.

```text
extensions: ["vehicle-v1", "models-v1", "lighting-v1"];
```

좌표는 기존 LINK와 같은 오른손 좌표계입니다. +Y는 위쪽이고, 자동차의 기본 전방은 로컬 -Z입니다. 길이는 m, 질량은 kg, 시간은 s, 힘은 N을 사용합니다. `maxSpeed`와 `reverseSpeed`는 m/s이며 화면의 km/h와 혼동하지 마세요. Element의 `rotation`과 설정의 `steerAngle`은 도 단위입니다.

이 프로필은 월드당 자동차 1대, 자동차의 직접 자식 부품 최대 96개, 정적 충돌체 최대 128개를 지원합니다. 계산은 120 Hz 고정 시간 간격을 사용하고, 차량 코어가 한 업데이트에서 받아들이는 시간은 최대 0.1초·12스텝입니다. 현재 Runtime은 그 전에 프레임 시간을 최대 .05초로 제한합니다. 긴 멈춤 후 시간을 무제한 따라잡지 않습니다. 렌더링 빈도가 물리 스텝을 직접 결정하지 않습니다.

## 자동차 Component

자동차의 최상위 Component에 `config.vehicle`를 선언합니다. 아래는 설정 발췌이며 실제 부품 Element와 Style은 별도로 작성합니다.

```text
component test_car {
  position: [0, 0, 8];
  config: {
    vehicle: {
      mass: 1200,
      engineForce: 8500,
      brakeForce: 14500,
      maxSpeed: 65,
      reverseSpeed: 12,
      wheelbase: 2.7,
      track: 1.65,
      wheelRadius: .34,
      steerAngle: 32,
      grip: 1.1,
      drag: .38,
      rollingResistance: .014,
      width: 1.9,
      length: 4.5,
      boundsMin: [-200, 0, -280],
      boundsMax: [200, 15, 80],
      crashStart: [0, 0, -20],
      crashHeading: 0,
      brakeStart: [26, 0, 8],
      brakeHeading: 0
    }
  };
  // 직접 자식 Component로 부품을 추가합니다.
}
```

| 설정 | 기본값 | 허용 범위 | 의미 |
| --- | --- | --- | --- |
| `mass` | 1200 | 100~20000 kg | 조립된 자동차의 총 질량. 부품 질량도 포함 |
| `engineForce` | 8500 | 0~100000 N | 최대 전진 구동력의 기준값 |
| `brakeForce` | 14500 | 100~200000 N | 제동력의 기준값 |
| `maxSpeed` | 65 | 1~100 m/s | 전진 속도 제한 |
| `reverseSpeed` | 12 | 1~30 m/s | 후진 속도 제한 |
| `wheelbase` | 2.7 | .5~10 m | 축간 거리 |
| `track` | 1.65 | .5~5 m | 좌우 바퀴 간 거리의 제작 메타데이터. 현재 단일 트랙 조향 모델의 힘 계산에는 사용하지 않으며 실제 부품 위치는 Element에 지정 |
| `wheelRadius` | .34 | .1~1.5 m | 바퀴 회전 계산의 기준 반지름 |
| `steerAngle` | 32 | 1~55° | 최대 조향각 |
| `grip` | 1.1 | .1~2 | 타이어가 전달할 수 있는 힘의 마찰 계수 |
| `drag` | .38 | 0~3 | 속도 제곱에 적용하는 저항 계수 |
| `rollingResistance` | .014 | 0~.2 | 구름 저항 계수 |
| `width` | 1.9 | .5~5 m | 차량 충돌 경계의 폭 |
| `length` | 4.5 | 1~12 m | 차량 충돌 경계의 길이 |
| `boundsMin` | `[-200,0,-280]` | 각 성분의 절댓값 ≤100000 | 주행 경계의 최솟값 |
| `boundsMax` | `[200,15,80]` | 각 성분의 절댓값 ≤100000 | 주행 경계의 최댓값 |
| `crashStart`, `brakeStart` | 자동차의 조립 위치 | 각 성분의 절댓값 ≤100000 | 충돌·가속제동 시험의 월드 출발 좌표 |
| `crashHeading`, `brakeHeading` | 자동차의 조립 yaw | -360000~360000° | 각 시험의 출발 방향 |

범위를 벗어나는 값·유한수가 아닌 값·알 수 없는 설정 필드는 로드 단계에서 거부됩니다. 각 축에서 `boundsMax`는 `boundsMin`보다 커야 하며, 수평 경계는 차량을 수용할 만큼 넓어야 합니다. 자동차 루트는 unit scale·yaw 회전만 사용하고, 그 조상은 항등 변환이어야 합니다. 조립 위치와 시험 출발 위치는 경계 안에서 장애물과 겹치지 않아야 하고, 출발 높이는 조립 위치의 Y와 같아야 합니다. 시험 출발 설정은 위치를 선언하는 것이며 자동 페달 조작은 브라우저의 시험 모드가 수행합니다.

총 질량은 부품 질량 합계보다 작을 수 없습니다. 부품의 질량은 표시용 설명에만 쓰이지 않으며, 분리된 부품은 남은 차체 질량에서 제외되지만 수치 안정성을 위해 초기 총 질량의 30%를 하한으로 둡니다. 그렇다고 이 초기 구현이 각 부품을 완전한 다물체 조인트로 연결해 해석하는 것은 아닙니다.

## 부품과 시각 요소

부품은 자동차의 **직접 자식 Component**로 만듭니다. Component 안의 Element는 기본 도형이나 GLB일 수 있습니다. GLB 파일 하나에 자동차 전체를 묶는 대신, 움직이거나 손상시킬 단위로 Component를 나누세요.

```text
component front_left_wheel {
  position: [-.825, .34, -1.35];
  config: {
    vehiclePart: {
      kind: "wheel",
      mass: 40,
      strength: 20000,
      crumple: .35,
      detach: true,
      axle: "front",
      side: -1,
      explode: [-1.3, .2, 0]
    }
  };
  element tire {
    geometry: {type: "cylinder", radius: .34, radiusTop: .34, height: .24};
    rotation: [0, 0, 90];
    style: "tire";
  }
}
```

`kind`는 `wheel`, `body`, `engine`, `suspension`, `frame`, `steering` 중 하나입니다. 바퀴는 로컬 X축으로 구르고 전륜은 로컬 Y축으로 조향합니다. `axle`은 `front` 또는 `rear`, `side`는 -1·0·1로 부품의 위치를 구분합니다. `explode`는 분해 보기에서 조립 위치에 더하는 로컬 이동량입니다.

충돌 위치와 부품 위치에 따라 손상이 나뉘며, 설정에 따라 부품이 찌그러져 보이거나 차체에서 분리됩니다. 이는 재질의 항복·파단이나 판재 변형을 계산하는 방식이 아닙니다. `strength`는 충격량을 정규화하는 근사 기준값(N·s), `crumple`은 손상에 따라 가하는 이동량의 기준(m)입니다. 실제 부품 재료의 항복 강도나 파괴 물성치처럼 해석하지 마세요.

부품 `mass`는 기본 40 kg·.01~5000 kg, `strength`는 기본 20000·100~1000000, `crumple`은 기본 .3 m·0~2 m, `detach`는 기본 `true`입니다. 기본 `kind`는 `body`, 기본 `axle`은 `rear`, 기본 `side`는 0입니다. `explode`는 각 성분의 절댓값이 20 이하인 벡터이며, 생략하면 부품의 조립 위치를 기준으로 바깥쪽·위쪽 이동량을 정합니다. 부품 조립 위치는 차량 로컬 원점으로부터 25 m 안에 있어야 합니다.

자동차 루트와 부품 Component의 변환은 차량 시스템이 관리합니다. 같은 Component에 Script로 지속적인 `setTransform`을 실행하면 덮어쓰기가 발생할 수 있습니다. 장식·조명·계기판을 움직이려면 그 아래 별도 Element를 조작하세요.

## 정적 충돌체

벽·방호벽 등의 Component에 `config.vehicleCollider`를 선언합니다. 충돌 크기와 보이는 모델 크기는 따로 설정하므로 둘을 맞춰 제작해야 합니다.

```text
component crash_barrier {
  position: [0, 1, -100];
  config: {
    vehicleCollider: {
      size: [8, 2, 1],
      restitution: .08,
      friction: .8
    }
  };
  element barrier {
    geometry: {type: "box", size: [8, 2, 1]};
    style: "concrete";
  }
}
```

초기 프로필의 충돌체는 yaw 회전만 사용하는 정적 상자입니다. `size`는 양의 세 성분이며 각각 10000 m 이하, `restitution`은 기본 .08·0~.7, `friction`은 기본 .8·0~2입니다. 충돌체와 그 조상은 yaw 회전과 unit scale을 사용해야 하며 차량 아래에 붙일 수 없습니다. 고속 이동의 시작·끝 사이를 쓸어 검사해 얇은 벽을 건너뛰는 문제를 줄입니다. 자동차가 벽을 치면 충격량과 감속의 근사값을 기록하고, 해당 부위의 부품 손상에 반영합니다. 평면 노면의 높이 규칙은 별개이며, 화면에 경사로를 그렸다고 경사로 주행이 자동으로 생기지는 않습니다.

## Script에서 상태와 패널 연결

차량 확장을 선언한 월드의 Script는 상태의 복사본을 읽을 수 있습니다.

```text
on onStart(ctx) {
  store panelTime = 0;
}
on onUpdate(ctx, deltaSeconds) {
  panelTime = panelTime + deltaSeconds;
  if (panelTime >= .1) {
    panelTime = 0;
    let car = ctx.getVehicle();
    ctx.setText("speed_display", str(car.speedKph) + " km/h");
  }
}
```

`speed_display`는 원래 `text`가 설정된 plane Element여야 하며, 이 Script는 Component에 연결하고 `world.link`의 `scripts`에도 등록해야 합니다. 표시 갱신을 일정 간격으로 제한하면 매 프레임 텍스처를 다시 만들 필요가 줄어듭니다.

| API | 결과 |
| --- | --- |
| `ctx.getVehicle()` | 현재 차량 상태와 `parts` 배열의 스냅샷 |
| `ctx.vehicleAction("reset")` | 자동차 수리·출발 위치 복귀·입력 해제 후 `true` |
| `ctx.vehicleAction("inspect")` | 분해 보기 전환. 속도의 절댓값이 0.2 m/s를 넘으면 `false` |

예를 들어 수리 버튼 Component의 `onInteract`에서 `ctx.vehicleAction("reset")`을 호출할 수 있습니다. `inspect`는 물리 부품을 분리·삭제하는 명령이 아니라 조립 구성을 보여 주는 표시 모드입니다. 알 수 없는 명령이나 확장을 선언하지 않은 월드에서의 차량 API 호출은 Script 오류가 됩니다.

상태에는 `available`, `position`, `heading`, `speed`, `speedKph`, `rpm`/`engineRpm`, `gear`, `steeringDegrees`, `throttle`, `brake`, `mass`, `damage`, `elapsed`, `distance`, `impacts`, `detachedParts`, `lastImpactSpeedKph`, `lastImpulse`, `peakDecelerationG`, `brakingDistance`가 포함됩니다. `parts`의 각 항목은 `id`, `kind`, `mass`, `damage`, `detached`입니다. `rpm`은 `engineRpm`과 같은 값입니다. 수치의 해석은 다음과 같습니다.

- `heading`과 `steeringDegrees`는 도 단위입니다. `speed`는 전방 축에 투영한 부호 있는 m/s, `speedKph`는 전체 수평 속력의 크기(km/h)입니다.
- `damage`와 부품의 `damage`는 0~1입니다. 전체 손상은 선언한 부품 질량으로 가중한 값입니다.
- `distance`와 `brakingDistance`는 m, `elapsed`는 시뮬레이션 s, `lastImpulse`는 N·s입니다. `lastImpactSpeedKph`는 충돌면의 법선 방향 접근 속도입니다.
- `peakDecelerationG`는 중력가속도 배수이며 충돌의 속도 변화를 **가정한 .12초 충돌 시간**으로 나눈 근사값도 포함합니다. 실제 센서의 순간 피크나 탑승자에게 가해지는 힘이 아닙니다.
- 바퀴의 손상·분리는 접지력을 낮추고, 엔진의 손상·분리는 구동력을 낮춥니다. 모든 부품 종류에 별도의 완전한 고장 모델이 있는 것은 아닙니다.

이 API는 키보드·컨트롤러의 원시 입력이나 장치 핸들을 Script에 노출하지 않습니다. 가속·조향은 브라우저의 탑승 모드가 전달하며, 차량 상태를 읽는 것만으로 서버에 정보를 전송하지 않습니다.

## 계산 범위

현재 제공하는 것은 구동력·제동력·저항·조향·타이어 접지 한계, 평면 차량 이동, 정적 상자와의 충돌, 부품별 손상·분리와 분해 보기입니다. 구동·제동과 수평 접지는 마찰 한계를 공유하며 공기 저항은 별도로 계산합니다. 엔진 회전수와 기어 표시는 단순화된 주행 상태 표현입니다.

다음 항목은 아직 이 프로필의 기능이 아닙니다.

- 유한요소 해석(FEM), 연체 물리, 실제 차체 패널의 재료 파괴 해석
- 모든 부품의 독립 강체·조인트, 완전한 서스펜션 운동학, 실제 파워트레인 해석
- 요철·경사면·점프·전복을 포함하는 완전한 3차원 차량 동역학
- 자동차끼리의 동적 충돌, 서버 권위의 멀티플레이 차량 동기화
- 실제 자동차의 제동 거리·충돌 안전성을 예측할 정도의 실측 보정

눈에 보이는 부품의 존재와 물리 해석의 정밀도는 구분해야 합니다. 이 버전은 같은 규격으로 차량과 시험장을 제작하고, 반복 가능한 입력으로 동작을 비교하는 출발점입니다. 수치는 실제 차량 설계나 안전 판단을 위한 검증 결과가 아닙니다.
