#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Self-contained native-size review. Read existing references without rewriting them."""

import base64
import hashlib
import io
from pathlib import Path
import sys
from zipfile import ZipFile
import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_fit3_signal import GROUPS
from review_fit3_utilities import foreground, layout_score

MEDIA = Path(__file__).resolve().parents[1] / "fit3/fw/media"
NOTES = {
    "VOX photo": "휴대폰의 미디어 제목을 시험 입력으로 사용합니다. 버튼 세 개를 눌러 각 키의 누름과 해제 신호를 대조합니다.",
    "VOX recording": "녹화 상태로 바꾼 뒤 다른 화면이 섞이지 않는지 확인합니다. 실제 블루투스 연결은 별도 확인이 필요합니다.",
    "VOX prompt": "삼성 카메라 대기 화면에서 화살표를 누르면 앱 연결 안내가 표시됩니다.",
    "Agenda": "날짜와 일정 전환, 시간 및 제목, 월간 화면 복귀와 연말 이동을 검사합니다.",
    "Empty day": "일정 없는 날로 넘어가면 직전 제목과 시각이 지워지고 선택한 날짜를 유지합니다.",
    "Health": "걸음 수와 거리는 순정 걸음 기록을 열고 심박수와 스트레스는 순정 상세 화면을 엽니다. 별도 진입과 요약에서 진입하는 경우를 나누어 검사합니다. 센서 측정 완료는 실기기에서 확인해야 합니다.",
    "Quick panel": "바로가기 6개, 밝기 막대 탭과 10단계 드래그, 연결 표시 갱신, 제목을 눌러도 테마 유지를 검사합니다.",
    "Charging": "순정 백분율 문구와 시험 시각을 사용합니다. 빈 눈금 색과 테두리가 다릅니다.",
    "Battery low": "9% 시험 입력입니다. 숫자와 중앙 및 좌우 게이지를 비교했습니다.",
    "Bluetooth": "영어 연결 해제 알림입니다. 한글 모드에서는 순정 안내를 유지합니다.",
    "Alarm edit": "시와 분, 반복 요일을 편집한 뒤 순정 저장 요청에서 시간과 요일 비트를 대조합니다. 자정과 오후 시간도 검사합니다.",
    "Alarm ring": "순정 알람 시각과 정지, 다시 알림 동작을 검사합니다.",
    "Timer input": "프리셋 목록에서 입력 화면을 열고 분 선택기를 두 번 움직입니다. 순정 저장 함수에 300초와 600초가 전달되고 START로 10분 타이머가 시작되는지 검사합니다. 시간 선택 범위는 순정 00~99입니다.",
    "Timer end": "정지와 다시 시작을 누른 뒤 순정 타이머 서비스 호출을 검사합니다.",
    "Lap history": "순정 스톱워치에 세 랩을 입력했습니다. 제목을 눌러도 테마를 유지하고 BACK으로 돌아갑니다.",
    "Heart rate": "순정 수치 칸에 72, 108, 미측정, 72를 차례로 입력해 갱신을 검사합니다. 하단 파형은 장식입니다.",
    "Stress": "순정 기록에서 점수와 시각을 읽습니다. 미측정, 0, 100, 38과 호흡 버튼의 이동 경로를 검사합니다.",
    "Sleep": "7시간 28분의 시험 기록과 22개 구간의 단계 색을 검사합니다. 화면을 누르면 순정 상세 정보가 나타납니다.",
    "Workout": "순정 운동 기록에 32분 14초, 2.48 km, 심박수 108, 3,306걸음을 입력합니다. 일시 정지 거부, 정지, 재개, 재정지 순서로 서비스 호출과 표시를 검사합니다.",
    "Incoming call": "승인된 수정안에 따라 거절과 메시지로 거절을 배치했습니다. 거절 요청과 답장 목록 열기를 검사합니다. 실제 통화와 문자 전송은 확인하지 않았습니다.",
    "Notification": "단일 텍스트 알림의 앱 이름과 발신자, 본문을 읽습니다. 시각은 현재 시계 값입니다. OPEN의 상세 화면 요청에서 그룹 ID를 대조합니다. 묶음 알림과 다른 유형은 순정 처리를 유지합니다.",
    "Power": "전원과 긴급 전화의 순정 터치 영역을 확인합니다. 실제 전원 종료와 긴급 전화는 실행하지 않습니다.",
    "PIN": "순정 숫자 키 10개의 위치와 순서를 확인했습니다. 잠금 해제는 실기기 확인이 필요합니다.",
}
HEADER = """<!doctype html><html lang=ko><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>Vox Relay · 화면 검토</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;padding:26px 14px;background:#0b1017;color:#e6effc;font:15px/1.65 -apple-system,sans-serif;max-width:1200px}h1{font-size:26px;margin:4px 0}small,p{color:#afbecf}small{overflow-wrap:anywhere}main{display:grid;gap:18px;grid-template-columns:repeat(auto-fit,minmax(min(548px,100%),1fr))}section{background:#141e29;border-radius:10px;padding:12px}h2{font-size:16px;margin:0 0 7px}b{float:right;font-size:13px;color:#83dad0}.bad b{color:#ffad84}figure{margin:0;display:flex;justify-content:space-between;gap:10px;color:#a7bfd9;font-size:13px}figure div{max-width:49%}img{display:block;width:100%;max-width:256px;height:auto;margin-top:4px}label{display:inline-block;margin-bottom:16px;cursor:pointer}body:has(input:checked) .good{display:none}section p{margin:9px 0 0;min-height:3em;font-size:14px}em{font-style:normal;color:#ffa989}
details{font-size:14px;color:#b2cce7}summary{cursor:pointer}details img{margin:8px auto}details small{display:block;text-align:center}
</style><body><small>VOX RELAY &nbsp; / &nbsp; FIT3 </small><h1>시안과 펌웨어 화면 비교</h1>"""


def encode(im):
    bio = io.BytesIO()
    im.save(bio, "PNG")
    return base64.b64encode(bio.getvalue()).decode()


def review(q, package):
    pages = []

    def add(group, cols, items, cutoff):
        sheet = Image.open(MEDIA / (group + ".png")).convert("RGB")
        for j, (title, path) in enumerate(items):
            x, y = 18 + (j % cols) * 274, 18 + (j // cols) * 420
            reference = sheet.crop((x, y, x + 256, y + 402))
            actual = Image.open(path).convert("RGB")
            assert actual.size == reference.size == (256, 402)
            a, b = foreground(reference), foreground(actual)
            edges = (
                (0, 55, 135, 242, 330, 402)
                if group.startswith("signal-")
                else (0, 44, 135, 242, 334, 402)
            )
            score = min(
                layout_score(a[u:v, 8:248], b[u:v, 8:248])
                for u, v in zip(edges, edges[1:])
            )
            pages.append((title, reference, actual, score, score < cutoff))

    add(
        "rites-approved",
        3,
        [("RITES", q / "face/menu-0.png")]
        + [
            (name, q / f"apps/{i}-0-active.png")
            for i, name in zip(
                (28, 34, 74, 29, 77),
                ("Media", "Find phone", "Weather", "Timer", "Stopwatch"),
            )
        ],
        0.9,
    )
    for group, ids, names in [
        ("017", [43, 140, 78, 71], ["World clock", "Calculator", "Calendar", "Camera"]),
        ("018", [8, 54, 144], ["Health", "Settings", "Alarm"]),
    ]:
        add(
            "approved-" + group,
            len(ids),
            [(name, q / f"extra/{i}-0.png") for i, name in zip(ids, names)],
            0.8,
        )
    for group, items in GROUPS.items():
        add(
            "signal-alerts-reply" if group=="alerts" else "signal-" + group,
            len(items),
            [
                (
                    name,
                    q
                    / (
                        "apps/" + key + ".png"
                        if "-" in key
                        else "system/" + key + "-0.png"
                    ),
                )
                for name, key in items
            ],
            0.9,
        )
    add("approved-022", 2, [("Agenda", q / "extra/agenda-0.png"),
                            ("Empty day", q / "extra/empty-0.png")], 0.9)
    add("approved-023", 3, [("VOX photo", q / "apps/remote-0.png"),
                            ("VOX recording", q / "apps/record-0.png"),
                            ("VOX prompt", q / "extra/hint-0.png")], 0.8)
    assert len(pages) == 35
    # Preserve the original pixel grid in each comparison pair.
    font = ImageFont.truetype(
        str(MEDIA.parents[2] / "build/fonts/JetBrainsMono.ttf"), 15
    )
    retry = Image.new("RGB", (558, 922), "#101820")
    pen = ImageDraw.Draw(retry)
    for index, title in enumerate(("Alarm edit", "Workout")):
        row = index
        pair = next(page for page in pages if page[0] == title)
        for col, caption in enumerate(("DESIGN", "FIRMWARE")):
            x, y = 15 + 272 * col, 41 + 458 * row
            pen.text(
                (x, y - 29),
                f"{title} / {caption}",
                font=font,
                fill="#86b7ff" if col else "#bec8d2",
            )
            retry.paste(pair[col + 1], (x, y))
    retry.save(q / "retry.png")
    digest = hashlib.sha256(package.read_bytes()).hexdigest()
    blocked = [t for t, _, _, _, bad in pages if bad]
    html = (
        HEADER
        + f"""<p>왼쪽은 시안, 오른쪽은 빌드한 펌웨어를 에뮬레이터에서 실행한 화면입니다. 원본은 256 × 402 픽셀이며 시험값을 사용했습니다. 실기기 캡처가 아닙니다.</p>
    <p>화면을 세로 방향으로 다섯 구역으로 나누고 각 구역의 밝은 픽셀이 상대 화면에서 가로와 세로 각 4픽셀 안에 있는지 양방향으로 검사합니다. 가장 낮은 비율을 표시합니다. 추가 앱 7개와 카메라 연동 화면 3개는 80%, 나머지는 90% 미만이면 재검토합니다. 색상과 글자 내용, 동작의 일치 여부는 별도 확인이 필요합니다.</p>
    <label><input type=checkbox> 차이가 큰 화면 {len(blocked)}개만 보기</label><main>"""
    )
    pixel_report = ["screen,layout_min,rgb565_different_pixels,different_over_32"]
    for i, (name, ref, actual, score, bad) in enumerate(pages, 1):
        html += f"""<section class="{'bad' if bad else 'good'}"><h2><b>{'재검토' if bad else '배치 기준 충족'} · {score:.1%}</b>{i:02} &nbsp; {name}</h2><figure>"""
        for caption, pic in (("시안", ref), ("펌웨어 실행 화면", actual)):
            html += f'<div>{caption}<img width="256" height="402" src="data:image/png;base64,{encode(pic)}" alt="{name} {caption}"></div>'
        a, b = np.asarray(ref, dtype=np.int16), np.asarray(actual, dtype=np.int16)
        changed = ((a >> [3, 2, 3]) != (b >> [3, 2, 3])).any(axis=2).sum()
        delta = np.abs(a - b).max(axis=2)
        strong = (delta > 32).sum()
        pixel_report.append(f"{name},{score:.4f},{changed},{strong}")
        diff = Image.fromarray(
            np.stack((delta, delta // 2, delta // 4), axis=2).astype("uint8")
        )
        html += (
            f'</figure><details><summary>픽셀 차이 보기</summary><img width="256" height="402" alt="픽셀 차이" src="data:image/png;base64,{encode(diff)}"><small>주황색이 밝을수록 차이가 큽니다. 102,912픽셀 중 RGB565 기준 {changed:,}개가 다릅니다. 시험값 차이도 포함됩니다.</small></details><p>'
            + NOTES.get(
                name, "주요 앱의 영어 화면입니다. 시험 데이터로 배치를 비교했습니다."
            )
            + "</p></section>"
        )
    (q / "pixels.csv").write_text("\n".join(pixel_report) + "\n")
    if (q / "system/18-0.png").exists():
        html += "<section><h2>추가 검사 · 순정 알림 상세</h2><figure>"
        for key, desc in (("19", "알림 팝업"), ("18", "알림 상세")):
            pic = Image.open(q / f"system/{key}-0.png")
            html += f'<div>{desc}<img width="256" height="402" src="data:image/png;base64,{encode(pic)}" alt="{desc}"></div>'
        html += "</figure><p>시험 본문은 “See you at the station at 8.”입니다. 팝업과 상세 모두 본문 전체를 비교합니다. 수신 날짜는 시험 데이터에 없습니다.</p></section>"
    for title, entries in (
        ("헬스 요약에서 순정 상세로 이동", (("from-health-32", "걸음·거리"),
                                  ("from-health-14", "심박수"), ("from-health-13", "스트레스"))),
        ("운동 데이터", (("0c", "자동 기록"), ("0e", "거리 저장"))),
        ("타이머 데이터", (("1e", "프리셋 관리"), ("20", "휴대폰 타이머"))),
    ):
        html += f"<section><h2>추가 검사 · {title}</h2><figure>"
        for key, desc in entries:
            with Image.open(q / f"system/{key}-0.png") as pic:
                html += f'<div>{desc}<img width="256" height="402" src="data:image/png;base64,{encode(pic)}" alt="{desc}"></div>'
        html += "</figure><p>서비스에 시험값을 넣고 순정 화면의 본문을 확인했습니다. 실제 기기와의 동기화는 별도 확인이 필요합니다.</p></section>"
    fault = q / "diagnostics/after-stock-False.png"
    if fault.exists():
        html += '<section class="bad"><h2>추가 검사 · 심박수 갱신</h2><figure>'
        for caption, path in (
            ("변경 전", fault.with_name("before-stock-False.png")),
            ("변경 후", fault),
        ):
            html += f'<div>{caption}<img width="256" height="402" src="data:image/png;base64,{encode(Image.open(path))}" alt="{caption}"></div>'
        html += "<p>기본 에뮬레이터에서 수치를 갱신하면 일부만 남습니다. 버퍼 동기화를 켠 진단 실행에서는 정상이며 실기기 여부는 미확인입니다.</p></section>"
    html += f"</main><small>SHA-256 &nbsp; {digest}</small></body></html>"
    (q / "review.html").write_text(html)
    with ZipFile(q / "review.zip", "w", 8) as archive:
        for path in sorted(q.rglob("*")):
            if path.is_file() and path.suffix in {
                ".html",
                ".png",
                ".csv",
                ".txt",
                ".frames",
            }:
                archive.write(path, path.relative_to(q))
    print("Review", len(pages), "screens. Flagged", len(blocked), blocked)
    if blocked or fault.exists():
        raise SystemExit(1)


if __name__ == "__main__":
    review(Path(sys.argv[1]), Path(sys.argv[2]))
