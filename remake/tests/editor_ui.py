"""Run with python remake/tests/editor_ui.py after building remake/ui."""
import os
import json
from pathlib import Path
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
source = root / "audio"
bundle = root / "out/ui/settings.js"


def exercise(page, desktop):
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.set_default_timeout(5000)

    def route(r):
        name = r.request.url.split("/")[-1]
        if name == "settings.js" and not bundle.exists() and os.getenv("EDITOR_ONLY"):
            r.fulfill(body="", content_type="application/javascript")
        elif name in {"editor.html", "catalog.js", "editor.js", "settings.js"}:
            r.fulfill(path=bundle if name == "settings.js" else source / name)
        else:
            r.abort()

    page.route("**/*",route)
    if desktop:
        page.add_init_script("""window.commands = [];
          window.chrome = window.chrome || {};
          window.chrome.webview = {
            addEventListener: (_,f) => window.recv=f,
            postMessage: m => {
              window.commands.push(m);
              if(m.op==='reload') window.recv({data:{op:'loaded',config:{revision:3,volume:45},online:true,autoUpdate:true}})
            }
          };""")
    page.goto("https://"+("editor.invalid" if desktop else "web.invalid")+"/editor.html")
    assert not errors, errors
    assert page.locator("#bank .row").count() == 48
    assert page.locator("#voice option").all_text_contents() == ["北京 · 肖丽君", "北京 · 小媛"]
    page.select_option("#speaker", "bj-en")
    assert page.locator("#bank .row").count() == 2
    page.select_option("#speaker", "")
    page.fill("#search", "共用英语提示音")
    assert page.locator("#bank .row").count() == 2
    original = page.evaluate("window.busEditor.read().preset")
    page.fill("#search", "beijing-en-arriving")
    page.locator("#bank .row").first.drag_to(page.locator("#list .row").nth(1))
    assert page.evaluate("window.busEditor.read().preset") != original
    page.click("#undo")
    assert page.evaluate("window.busEditor.read().preset") == original
    page.once("dialog", lambda dialog: dialog.accept("自定义说明"))
    page.get_by_role("button",name="编辑素材说明").first.click()
    result = page.evaluate("window.busEditor.read()")
    assert result["metadata"]["bj-en/beijing-en-arriving"] == "自定义说明"
    page.evaluate("d=>window.busEditor.load(d)",result)
    assert page.evaluate("window.busEditor.read()")==result
    if not os.getenv("EDITOR_ONLY"):
        page.get_by_role("button",name="报站设置").click()
        page.get_by_placeholder("例如 专73路").fill("专73路")
        if desktop:
            page.locator("dialog .primary").click()
            sent = page.evaluate("window.commands.at(-1)")
            assert sent["op"]=="save" and sent["revision"]==3
            assert sent["patch"]["route_number"]=="专73路"
            assert sent["patch"]["metadata"]==result["metadata"]
            page.evaluate("window.recv({data:{op:'error',message:'保存失败'}})")
            assert page.get_by_placeholder("例如 专73路").input_value()=="专73路"
        else:
            assert not page.is_visible("#apply")
            with page.expect_download() as output:
                page.get_by_role("button",name="导出 JSON").click()
            assert json.loads(output.value.path().read_text("utf8"))["metadata"]==result["metadata"]
    assert not errors, errors
    page.close()


if __name__ == "__main__":
    with sync_playwright() as driver:
        browser = driver.chromium.launch(headless=True,timeout=10000,
            executable_path=os.getenv("CHROMIUM_PATH"),args=["--disable-gpu"])
        exercise(browser.new_page(),False)
        if not os.getenv("EDITOR_ONLY"):
            exercise(browser.new_page(),True)
        browser.close()
        print("Editor checks passed")

