#!/usr/bin/env python3
"""다이어그램 HTML 검사: 구조 확인 + 조작 테스트 + 스크린샷 (Google Chrome 필요, 추가 패키지 없음)

사용: check.py <파일.html> <결과 폴더> [조작 테스트.js]
조작 테스트.js: 페이지 안에서 실행된다. check("이름", 조건)을 호출하면 OK/FAIL을 모아 출력한다.
"""
import pathlib, re, subprocess, sys

html_path = pathlib.Path(sys.argv[1]).resolve()
out = pathlib.Path(sys.argv[2]).resolve(); out.mkdir(parents=True, exist_ok=True)
source = html_path.read_text(encoding="utf-8")
failed = False

# 1) 구조: 태그 짝, getElementById가 찾는 id
markup = re.sub(r"<script>.*?</script>", "", source, flags=re.S)
for tag in ("section", "div", "table", "button"):
    opened, closed = len(re.findall(rf"<{tag}\b", markup)), markup.count(f"</{tag}>")
    if opened != closed:
        failed = True; print(f"FAIL tag <{tag}> {opened} / {closed}")
missing = set(re.findall(r"getElementById\(\s*['\"]([^'\"]+)", source)) - set(re.findall(r'id="([^"]+)"', source))
if missing:
    failed = True; print("FAIL missing ids:", missing)

def chrome(*args):
    return subprocess.run(["google-chrome", "--headless=new", "--disable-gpu", "--hide-scrollbars",
                           f"--user-data-dir={out}/profile", "--virtual-time-budget=4000", *args],
                          capture_output=True, text=True, timeout=60).stdout

# 2) 조작 테스트: 임시 복사본 끝에 테스트를 붙여 실행하고 결과를 DOM에서 읽는다
test_js = pathlib.Path(sys.argv[3]).read_text(encoding="utf-8") if len(sys.argv) > 3 else ""
harness = """<script>window.__log=[];window.onerror=function(m){__log.push('FAIL error '+m)};</script>"""
runner = "<script>function check(n,c){__log.push((c?'OK ':'FAIL ')+n)}\ntry{" + test_js + \
    "}catch(e){__log.push('FAIL exception '+e)}\nvar r=document.createElement('pre');r.id='__result';r.textContent=__log.join('\\n');document.body.appendChild(r);</script>"
copy = out / "test_copy.html"
copy.write_text(source.replace("<head>", "<head>" + harness, 1).replace("</body>", runner + "</body>", 1), encoding="utf-8")
found = re.search(r'<pre id="__result">(.*?)</pre>', chrome("--dump-dom", copy.as_uri()), re.S)
if not found:
    failed = True; print("FAIL 조작 테스트 결과를 읽지 못했다")
else:
    print(found.group(1) or "(조작 테스트 없음, 스크립트 오류 없음)")
    failed |= "FAIL" in found.group(1)

# 3) 스크린샷: 넓은 화면, 좁은 화면, 다크 모드
for name, width, extra in (("wide", 1000, []), ("narrow", 500, []), ("dark", 1000, ["--force-dark-mode"])):
    chrome(f"--window-size={width},2400", f"--screenshot={out}/{name}.png", *extra, html_path.as_uri())
    print("shot", out / f"{name}.png")
sys.exit(1 if failed else 0)
