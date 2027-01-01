// Run from the repo root with playwright-core and Chrome. No physical radio is accessed.
// QA_SHOTS optionally names a directory for screenshots. QA_WIDTH defaults to 390.
const { chromium } = require("playwright-core"),
  http = require("http"),
  fs = require("fs"),
  path = require("path"),
  assert = require("assert");
let blocked = false,
  errors = [];
const server = http
  .createServer((req, res) => {
    if (blocked) {
      req.socket.destroy();
      return;
    }
    let f = decodeURIComponent(req.url.split("?")[0]).slice(1);
    if (f.includes("..") || f.includes("\\")) {
      res.writeHead(400);
      res.end();
      return;
    }
    if (f === "dashboard/") f += "glyph.html";
    if (
      (!f.startsWith("dashboard/") &&
        !["privacy.html", "flasher/firmware.json"].includes(f)) ||
      f.includes("..") ||
      !fs.existsSync(f)
    ) {
      res.writeHead(404);
      res.end();
      return;
    }
    res.setHeader(
      "content-type",
      {
        js: "application/javascript",
        html: "text/html",
        css: "text/css",
        svg: "image/svg+xml",
        json: "application/json",
      }[f.split(".").pop()] || "application/octet-stream",
    );
    fs.createReadStream(f).pipe(res);
  })
  .listen(0, "127.0.0.1", async () => {
    const b = await chromium.launch({
        channel: "chrome",
        headless: true,
        args: ["--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1"],
      }),
      p = await b.newPage({
        viewport: { width: Number(process.env.QA_WIDTH) || 390, height: 844 },
        isMobile: true,
        hasTouch: true,
      });
    try {
      p.on("pageerror", (err) =>
        errors.push("ERROR", err.message, err.stack.slice(0, 240)),
      );
      p.on("response", (r) => {
        if (r.status() >= 400) console.log(r.status(), r.url());
      });
      await p.addInitScript(() => {
        window.GlyphNative = { isApp: true };
        localStorage.glyph_guide_seen_v3 = "1";
        localStorage.glyph_notify_v1 = '{"asked":true}';
      });
      await p.goto(
        "http://127.0.0.1:" + server.address().port + "/dashboard/glyph.html",
      );
      await p.evaluate(() => navigator.serviceWorker.ready.then(() => true));
      blocked = true;
      await p.context().setOffline(true);
      await p.reload();
      const snap = async (k) => {
        await p.waitForTimeout(500);
        if (process.env.QA_SHOTS)
          return p.screenshot({
            path: path.join(process.env.QA_SHOTS, k + ".png"),
          });
      };
      await snap("home");
      assert(
        await p.evaluate(async () => (await loadPlaces()).rows.length > 100000),
      );
      await p.click(".sos-access");
      assert(await p.isDisabled("#rescue-send"));
      await p.evaluate(() => fieldEl("rescue").close());
      await p.evaluate(() => {
        window.lines = [];
        window.rx = (s) =>
          handleIncomingData({
            target: { value: new TextEncoder().encode(s) },
          });
        isConnected = true;
        txChar = {
          writeValue: async (bytes) =>
            lines.push(new TextDecoder().decode(bytes).trim()),
        };
        setControlsEnabled(true);
        fieldEl("link-text").textContent = "Connected";
        [
          "SYS_SEC:0",
          "SYS_CHAT:0",
          "SYS_CAPS:mt|med|mtnet|grp|safe|addr",
          "SYS_ACC:4.7|120|4.5|8.0|896.4|8.1|1.26|3",
          "SYS_GPS:45.816123,25.678901",
          "SYS_ENV:12.4,71",
          "SYS_SATS:12",
          "SYS_TIME:14:32",
          "SYS_BATT:85",
          "SYS_NODE:!00000001|Ana|ANA|4|14|1|0||",
          "SYS_NODE:!00000002|Ana|ANA|4|14|1|0||",
          "SYS_NODES_END",
        ].forEach(rx);
      });
      await snap("gps");
      assert.equal(await p.textContent("#sky-alt"), "896 m");
      assert(await p.isVisible("#course-needle"));
      assert(await p.evaluate(() => daylight({lat:0,lng:0},Date.UTC(2026,2,20,12)).startsWith("Sunset in ~6h")));
      await p.click("#course-dial");
      assert((await p.textContent("#info-detail")).includes("1.26"));
      await p.keyboard.press("Escape");
      assert((await p.textContent("#field-course")).includes("120°"));
      await p.click("#card-safety .info-dot");
      assert(await p.isVisible("#field-info"));
      await p.keyboard.press("Escape");
      await p.evaluate(() => {
        confirmSOS();
        closeAlert();
      });
      assert(!(await p.evaluate(() => lines.includes("BC@"))));
      await p.evaluate(() => {
        markBase();
        fieldEl("confirm-btn").click();
        rx("SYS_GPS:45.819321,25.679103");
        rx("SYS_SAFE:1|1432");
        openRescue();
      });
      await snap("sos");
      await p.click("#rescue-qr");
      assert(await p.locator("#info-code svg").count());
      await p.evaluate(() => fieldEl("field-info").close());
      await p.evaluate(() => {
        fieldEl("rescue").close();
        startDirectMessage("!00000002");
        fieldEl("msg-input").value = "Salut";
        return sendTextInput();
      });
      assert(
        (await p.evaluate(() => lines)).includes("CMD_TEXT:!00000002|Salut"),
      );
      await snap("dm");
      assert(await p.evaluate(async () => {
        rx("SYS_CAPS:mt|med|mtnet|grp|safe|addr|txref");
        await sendQuick("Arrived");
        await sendQuick("Wait for me");
        const ids = lines.filter(l => l.startsWith("CMD_TX:")).map(l => l.slice(7).split("|")[0]);
        if (ids.length !== 2) return false;
        const state = id => document.querySelector('[data-msgid="' + id + '"] .msg-status')?.textContent;
        rx("SYS_TXSTATUS:" + ids[1] + "|sent");
        rx("SYS_TXSTATUS:" + ids[0] + "|heard");
        rx("SYS_ACK:Ana|Ana: 12345678>M");
        const ok = state(ids[0]) === "radio ACK" && state(ids[1]) === "sent on air";
        rx("SYS_TXSTATUS:" + ids[1] + "|relayed");
        rx("SYS_CAPS:mt|med|mtnet|grp|safe|addr");
        return ok && state(ids[1]) === "relayed";
      }));
      assert(await p.evaluate(() => {
        // Meshtastic apponly_pb2.ChannelSet.SerializeToString(), public + two test groups + LoRa config.
        const proto = GROUP_LINK + "CgMSAQEKGBIQAAECAwQFBgcICQoLDA0ODxoETm9yZAonEiAAAQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHxoDU3VkEgIIAQ==";
        const opts = groupChannels(proto);
        if (opts.length !== 2 || opts[0].key.length !== 16 || opts[1].key.length !== 32) return false;
        document.getElementById("group-link").value = proto;
        joinGroup();
        const select = document.getElementById("group-choice");
        if (select.hidden || select.options[2].text !== "#2 · Sud" || select.value !== "") return false;
        select.value = "1";
        joinGroup();
        resetChannelChoice();
        const bytes = name => groupBytes(groupLink(newGroup(name)).split("#")[1].replace(/-/g, "+").replace(/_/g, "/"));
        const all = [10,3,18,1,1,...bytes("Nord"),...bytes("Sud")];
        const link = GROUP_LINK + groupB64(all);
        return groupChannels(link).map(g => g.name).join() === "Nord,Sud"
          && !readGroupLink(link) && !groupChannels(GROUP_LINK + groupB64(all.slice(0,-1))).length
          && !document.getElementById("lic-setup");
      }));
      assert(await p.evaluate(() => lines.some(l => l === "CMD_GRP:Sud|AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=")));
      await p.evaluate(async () => {
        await sendQuick("Send position");
      });
      assert(
        await p.evaluate(() =>
          lines.some((l) => l.startsWith("CMD_TEXT:!00000002|45.81932,")),
        ),
      );
      await p.evaluate(() => {
        rx("[TX]: M: /dm !00000002 Salut");
        rx("Ana !00000002 (DM): hello");
        rx("SYS_GRP:Test|" + groupB64(newGroup("Test").key));
        openGroup();
      });
      await snap("group");
      assert(
        await p.evaluate(() => readGroupLink(groupLink(group)).name === "Test"),
      );
      assert(
        await p.evaluate(() => fieldEl("sec-badge").textContent === "PRIVATE"),
      );
      assert(
        await p.evaluate(
          () => !document.querySelector("[data-kind=dm]").hidden,
        ),
      );
      await p.evaluate(async () => {
        closeGroup();
        rx("SYS_SAFE:2|150");
        answerCheck();
        fieldEl("msg-input").value = "secret";
        await setSecureMode("OFF");
        rx("SYS_SEC:0");
        rx("SYS_CHAT:0");
      });
      assert(
        await p.evaluate(
          () =>
            fieldEl("check-in").open &&
            lines.includes("CMD_SAFEOK") &&
            !fieldEl("msg-input").value,
        ),
      );
      await p.evaluate(() => {
        rx("SYS_SAFE:0|0");
        startDirectMessage("!00000002");
      });
      assert(
        await p.evaluate(
          () =>
            !fieldEl("check-in").open &&
            fieldEl("msg-input").value === "secret",
        ),
      );
      await p.evaluate(async () => {
        rx("SYS_NODE:!00000002|Ana|ANA|4|14|0|0||");
        await sendTextInput();
        fieldEl("confirm-btn").click();
      });
      assert(
        await p.evaluate(
          () =>
            lines.includes("CMD_KEY:!00000002") &&
            !lines.some((l) => l.includes("secret")),
        ),
      );
      await p.evaluate(() => {
        closeGroup();
        switchTab("tab-control");
      });
      await snap("settings");
      await p.fill("#settings-search", "medical");
      assert(await p.isVisible("#card-medical"));
      await p.fill("#settings-search", "");
      await p.click("#card-medical .info-dot");
      assert(await p.isVisible("#field-info"));
      await p.keyboard.press("Escape");
      await p.evaluate(() => {
        rx("Test !00000003 (public): Test SOS! NO GPS FIX");
      });
      assert(
        await p.evaluate(
          () => !!document.querySelector(".msg.sos:not([hidden])"),
        ),
      );
      await p.evaluate(() => {
        storeAreas([{n:45.83,s:45.8,w:25.65,e:25.69,layer:"vector",tiles:185,at:Date.now()}]);
        switchTab("tab-files");
      });
      assert(await p.isVisible("#area-list button"));
      await snap("files");
      await p.click("#area-list button");
      await p.waitForTimeout(1000);
      await snap("map");
      assert(await p.isVisible("#grid-info"));
      assert(await p.evaluate(() => getComputedStyle(fieldEl("map-grid")).backgroundImage.includes("gradient")));
      await p.evaluate(async () => {
        rx("SYS_GPS:NO FIX");
        if (!fieldEl("course-needle").classList.contains("hidden") || !fieldEl("sky-row").classList.contains("hidden")) throw Error("stale GNSS");
        if (!fieldEl("rescue-pos").textContent.includes("Last known"))
          throw Error("stale fix");
        rx("SYS_CAPS:mt|med");
        rx("SYS_NODE:!00000001|Ana|ANA|4|14|1|0||");
        startDirectMessage("!00000001");
        await sendQuick("OK");
        if (!lines.includes("/dm !00000001 OK")) throw Error("legacy");
      });
      await p.evaluate(() => {
        switchTab("tab-status");
        userDisconnected = true;
        onDisconnected();
      });
      assert.deepStrictEqual(errors, []);
      console.log("Offline complete");
    } catch (e) {
      console.error(e, errors);
      process.exitCode = 1;
    } finally {
      await b.close();
      server.close();
    }
  });
