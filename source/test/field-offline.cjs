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
      context = await b.newContext({
        viewport: { width: Number(process.env.QA_WIDTH) || 390, height: 844 },
        isMobile: true,
        hasTouch: true,
      }), p = await context.newPage();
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
      const spare=await p.context().newPage();
      await spare.addInitScript(()=>{
        Object.defineProperty(navigator,'geolocation',{value:{getCurrentPosition:cb=>cb({
          coords:{latitude:45.123,longitude:25.123,accuracy:11},timestamp:Date.now()
        })}});
      });
      await spare.goto(new URL("phone-gps.html",p.url()).href);
      await spare.click("#locate");
      assert((await spare.inputValue("#fix")).startsWith("45.123000,25.123000,"));
      await spare.close();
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
      assert.equal(await p.locator("#political-open").count(),0);
      await p.evaluate(()=>{
        switchTab("tab-files");setFilesView("books");
      });
      await p.click("#en-library button");
      await p.waitForSelector("#en-topics details");
      assert.equal(await p.locator("#en-topics details").count(),24);
      await p.fill("#guide-query","adult cpr");
      await p.click("#en-topics summary:visible");
      await snap("firstaid");
      await p.evaluate(()=>{fieldEl("en-guides").close();switchTab("tab-status")});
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
      await p.evaluate(()=>{
        rx("SYS_KIT:1|1|-5|35|0|4.5|17.3|450|620|300|-1|2160|0");
        if(kitData.rest[2]!==300) throw Error("Kit status");
        if(!guardianCheck({at:Date.now()-960000,lat:null,lon:null}).alarm) throw Error("silence");
        if(guardianCheck({at:Date.now(),lat:47,lon:24}).alarm!=="Beyond limit") throw Error("separation");
        if(guardianCheck({at:Date.now(),lat:null,lon:24}).alarm) throw Error("no location");
        markTransmission("M1","sent");
        if(radioPending.size) throw Error("radio opt in");
        fieldEl("radio-log").checked=true;
        markTransmission("M1","sent");markTransmission("M1","heard");
        if(radioSamples.length!==1) throw Error("radio history");
        showRadioMap();wipeRadio();
        if(radioSamples.length || radioLayer) throw Error("clear history");
        openKit("energy");
      });
      assert((await p.textContent("#kit-rates")).includes("5h 0m"));
      await snap("expedition");
      await p.evaluate(()=>{
        fieldEl("kit").close();
        fieldEl("backup-pos").value="45,25,100,2";importBackup();
        if(backupLayer) throw Error("stale phone fix");
        fieldEl("backup-pos").value="45,25,"+Date.now()+",5";importBackup();
        if(!backupLayer || lastDeviceFix.lat===45) throw Error("phone GPS isolation");
        backupLayer.remove();backupLayer=null;switchTab("tab-status");
      });
      await p.click(".sos-access");
      await p.click("#help-test");
      await snap("practice");
      for(let i=0;i<5;i++) await p.click("#drill-next");
      assert(!(await p.isVisible("#drill")));
      await p.click(".sos-access");
      await p.click("#help-draft");
      assert(await p.isDisabled("#help-chat"));
      await p.fill("#help-count","2");
      await p.selectOption("#help-case","3");
      await snap("help");
      assert((await p.textContent("#help-preview")).includes("Blocat / Stranded"));
      assert((await p.textContent("#help-preview")).includes("45.81612"));
      await p.evaluate(()=>{
        lastReading.at-=60000;previewHelp();
        if(!fieldEl("help-preview").textContent.includes("ULTIM / LAST")) throw Error("stale fix");
        lastReading.at+=60000;
        const oldTarget=helpTarget;helpTarget="inbox";stageHelp();
        if(!fieldEl("help-sheet").open || fieldEl("msg-input").value) throw Error("changed target");
        helpTarget=oldTarget;previewHelp();
      });
      await p.click("#help-chat");
      assert((await p.inputValue("#msg-input")).includes("2 persoane"));
      assert.equal(await p.evaluate(()=>lines.filter(s=>s.includes("SOS!") || s==="BC@").length),0);
      await p.fill("#msg-input","");
      await p.evaluate(()=>switchTab("tab-status"));
      await p.evaluate(()=>{rx("SYS_GPS:NO FIX");rx("SYS_MAG:271")});
      assert((await p.textContent("#field-course")).includes("MAG / IMU · 271°"));
      await snap("mag");
      await p.evaluate(()=>{boardHeading.at-=5000;updateField()});
      assert(!(await p.isVisible("#course-needle")));
      await p.evaluate(()=>{
        rx("SYS_MAG:360");
        if(boardHeading!==null) throw Error("invalid magnetic data");
        rx("SYS_ACC:4.7|120|4.5|8.0|896.4|8.1|1.26|3");
        rx("SYS_GPS:45.816123,25.678901");
        rx("SYS_MAG:-1");
      });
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
      assert(!(await p.isVisible("#quick-bar")));
      await p.click("#recipient");
      assert(await p.isVisible("#sec-dm"));
      await snap("picker");
      await p.keyboard.press("Escape");
      const sentBefore = await p.evaluate(()=>lines.filter(l=>l.startsWith("CMD_TEXT:")).length);
      await p.click("#open-quick");
      await p.click("#quick-bar button:first-child");
      assert.equal(await p.inputValue("#msg-input"),"OK");
      assert.equal(await p.evaluate(()=>lines.filter(l=>l.startsWith("CMD_TEXT:")).length),sentBefore);
      await p.fill("#msg-input","");
      await p.click("#recipient");
      await p.click("#sec-sec");
      await p.waitForFunction(()=>lines.includes("CMD_SEC:ON"));
      assert.equal(await p.textContent("#recipient-title"),"Ana");
      await p.evaluate(()=>rx("SYS_CHAT:1"));
      assert.equal(await p.textContent("#recipient-title"),"My team");
      await p.click("#recipient");
      await p.click("#sec-pub");
      await p.waitForFunction(()=>lines.includes("CMD_SEC:OFF"));
      await p.evaluate(()=>rx("SYS_CHAT:0"));
      assert.equal(await p.textContent("#recipient-title"),"Public");
      await p.evaluate(()=>startDirectMessage("!00000002"));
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
      await p.evaluate(() => {
        rx("SYS_CAPS:mt|med|mtnet|grp|safe|addr|txref|field");
        rx("SYS_FIELD:0|0|0|210|0|3.91|0|0|0|0");
        rx("SYS_ENV:17,97");
      });
      await snap("device");
      await p.click("#card-fw .settings-row");
      assert(await p.isVisible("#card-fw .card"));
      await p.click('#settings-seg [data-area=app]');
      assert(!(await p.isVisible("#card-fw")));
      await p.click("#card-app .settings-row");
      assert(await p.isVisible("#card-app .card"));
      await p.click('#settings-seg [data-area=field]');
      await p.evaluate(()=>{
        rx("SYS_TRIP:1|1234|1500");
        rx("SYS_GUARD:1|1|1|1|1|0|2|190|0|0|25|2");
        if(devTrip.distM!==1234 || devTrip.elapsedS!==1500) throw Error("Guard changed the active recording");
        rx("SYS_TRIP:0|0|0");
      });
      assert((await p.textContent("#trip-summary")).includes("ACK 2 min ago"));
      assert((await p.textContent("#trip-summary")).includes("+155 min"));
      await p.evaluate(()=>{
        if(returnBudget(200)!=="-20 min / LOW") throw Error("return deficit");
        rx("SYS_TRAIL:1||120|45.81000|25.67000");
        if(ackFix) throw Error("pin disabled");
      });
      await p.evaluate(()=>{
        rx("SYS_GUARD:1|1|1|1|1|1|2|190|0|0|25|2");
        rx("SYS_TRAIL:-1|N40E020.GLA|125|45.81000|25.67000");
      });
      assert((await p.textContent("#trip-summary")).includes("N40E020.GLA"));
      await p.click("#ack-place");
      assert(await p.evaluate(()=>map.hasLayer(ackLayer) && ackFix.lat===45.81));
      await p.evaluate(()=>{
        rx("SYS_TRAIL:2||-1|0.00000|0.00000");
        if(ackFix || ackLayer) throw Error("pin retained");
        switchTab("tab-control");
      });
      await p.click('#settings-seg [data-area=field]');
      assert((await p.textContent("#trip-summary")).includes("Cells readable"));
      assert(await p.isVisible("#card-field"));
      await p.click("#card-field .settings-row");
      assert(await p.evaluate(()=>document.querySelector(".t-hum").classList.contains("damp")));
      await snap("settings");
      assert((await p.textContent("#hint-reserve")).includes("3h 30m"));
      await p.click("#sw-lastFix");
      assert(await p.isVisible("#confirm-btn"));
      assert(!(await p.evaluate(()=>lines.includes("CMD_FIELD:lastFix|1"))));
      await p.click("#confirm-btn");
      await p.waitForFunction(()=>lines.includes("CMD_FIELD:lastFix|1"));
      assert(!(await p.isChecked("#sw-lastFix")));
      await p.evaluate(()=>rx("SYS_FIELD:0|1|0|210|0|3.91|0|0|1|0"));
      assert(await p.isChecked("#sw-lastFix"));
      await p.click("#sw-climate");
      await p.waitForFunction(()=>lines.includes("CMD_FIELD:climate|1"));
      await p.evaluate(()=>rx("SYS_FIELD:0|1|1|210|-1|3.91|0|0|1|0"));
      assert((await p.textContent("#hint-climate")).includes("Insert SD"));
      await p.click("#sw-reserve");
      await p.waitForFunction(()=>lines.includes("CMD_FIELD:reserve|1"));
      await p.evaluate(()=>rx("SYS_FIELD:1|1|1|-1|1|3.51|0|0|1|1"));
      assert(await p.isChecked("#sw-reserve"));
      await p.evaluate(async () => {
        rx("SYS_PWR:0");
        await setPwr("ECO",1);
        if(fieldEl("pwr-eco").classList.contains("active"))throw Error("unconfirmed power mode");
        rx("SYS_PWR:1");
        if(!fieldEl("pwr-eco").classList.contains("active"))throw Error("missing power confirmation");
        fieldEl("inp-team").value="Test";
        await saveTeam();
        if(!teamCheck)throw Error("unconfirmed team");
        rx("SYS_TEAMNAME:Test");
        if(teamCheck || currentTeam!=="Test")throw Error("missing team confirmation");
        devRoute={name:"Test",file:"route.kml"};
        updateReturnButtons();
        toggleBoardTrail();
        fieldEl('confirm-btn').click();
      });
      await p.waitForFunction(()=>lines.includes("CMD_FIELD:return|1"));
      await p.evaluate(()=>{rx("SYS_FIELD:1|1|1|-1|1|3.5|1|0|1|1");devRoute=null;});
      await p.waitForTimeout(600);
      assert(await p.evaluate(()=>isConnected && fieldState.back === 1 && lines.includes("CMD_PWR:1")));
      await p.click("#card-kit .settings-row");
      await p.click("#rescue-guide");
      assert.strictEqual(await p.locator("#info-code details").count(),4);
      await p.locator("#info-code summary").first().click();
      assert(await p.isVisible("#info-code details[open] p"));
      await snap("rescue");
      await p.keyboard.press("Escape");
      await p.fill("#settings-search", "medical");
      assert(await p.isVisible("#card-medical"));
      await p.fill("#settings-search", "");
      await p.click("#card-medical .settings-row");
      assert(!await p.isVisible("#med-idle-row"));
      await p.evaluate(()=>rx("SYS_MEDIDLE:0"));
      await p.click("#med-idle");
      assert(!await p.isChecked("#med-idle"));
      assert(!await p.evaluate(()=>lines.includes("CMD_MEDIDLE:1")));
      await p.click("#confirm-btn");
      await p.waitForFunction(()=>lines.includes("CMD_MEDIDLE:1"));
      await p.evaluate(()=>rx("SYS_MEDIDLE:1"));
      assert(await p.isChecked("#med-idle"));
      assert(!await p.isVisible("#med-gps-row"));
      await p.evaluate(()=>rx("SYS_MEDGPS:0"));
      await p.click("#med-gps");
      assert(!await p.evaluate(()=>lines.includes("CMD_MEDIDLE:2")));
      await p.click("#confirm-btn");
      await p.waitForFunction(()=>lines.includes("CMD_MEDIDLE:2"));
      await p.evaluate(()=>{rx("SYS_MEDIDLE:1");rx("SYS_MEDGPS:1")});
      assert(await p.isChecked("#med-gps"));
      if (process.env.QA_SHOTS) {
        await p.locator("#card-medical").evaluate(el => el.scrollIntoView({block:"center"}));
        await p.waitForTimeout(3500);
      }
      await snap("medical");
      await p.click("#med-idle");
      await p.waitForFunction(()=>lines.includes("CMD_MEDIDLE:0"));
      await p.evaluate(()=>rx("SYS_MEDIDLE:0"));
      assert(!await p.isChecked("#med-idle"));
      assert(!await p.isVisible("#med-gps-row"));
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
      await p.click('#files-seg [data-view=maps]');
      assert(!(await p.isVisible("#card-sd")));
      assert(await p.isVisible("#area-list button"));
      await p.waitForTimeout(3000);
      assert((await p.getAttribute("#atlas-europe a.atlas-link:first-of-type","href")).endsWith("GLYPH-Europe.zip"));
      assert((await p.getAttribute("#atlas-europe a.atlas-link:nth-of-type(2)","href")).endsWith("GLYPH-Romania.zip"));
      assert((await p.getAttribute("#atlas-europe a.atlas-link:last-of-type","href")).endsWith("GLYPH-Field-EN.zip"));
      await snap("files");
      await p.click("#area-list button");
      await p.waitForTimeout(1000);
      await snap("map");
      assert(await p.isVisible("#grid-info"));
      assert(await p.evaluate(() => getComputedStyle(fieldEl("map-grid")).backgroundImage.includes("gradient")));
      await p.evaluate(async () => {
        const points=[[45.81,25.68,1],[45.817,25.679,150000],[45.818,25.679,160000],[45.819321,25.679103,170000]];
        if (returnLegs(points).length !== 2) throw Error("gap");
        await dbPut("sessions",{id:"S111",points,startedAt:Date.now()-170000,endedAt:Date.now()});
        setFilesView("phone");
        switchTab("tab-files");
        await renderSessions();
      });
      await snap("tracks");
      await p.evaluate(() => {
        const data = Array.from({length:48},(_,i) => {
          const margin = 4+3*Math.sin(i/5);
          return ["02-01-2027","12:00",300*i,18,80,18-margin,margin,3.8,80-i,0,0].join(",");
        });
        showClimateLog(data.join("\n"));
      });
      assert.equal(await p.locator(".climate-plot rect").count(),96);
      await snap("climate");
      await p.keyboard.press("Escape");
      await p.click(".trail-mini");
      await p.click("#confirm-btn");
      await p.waitForTimeout(600);
      assert(await p.isVisible("#return-panel"));
      assert((await p.textContent("#return-label")).includes("gap"));
      await snap("return");
      await p.evaluate(async () => {
        if ((await findSession('S111')).points[0][0] !== 45.81) throw Error('track changed');
        rx("SYS_GPS:45.81865,25.67905");
        if (returnTrip.off || !fieldEl("return-distance").textContent.includes("left")) throw Error("between samples");
        const multipart=kmlLatLons("<kml><coordinates>25,45 25.0001,45</coordinates><coordinates>25.0002,45 25.0003,45</coordinates></kml>");
        if (returnLegs(multipart).length!==2 || !sessionToKML({startedAt:1,points:multipart}).includes("</Placemark><Placemark>")) throw Error("KML segments");
        rx("SYS_GPS:45.86,25.70");
        if (!fieldEl('return-distance').textContent.includes('away')) throw Error('off trail');
        rx("SYS_GPS:NO FIX");
        if (fieldEl('return-distance').textContent !== 'GPS needed') throw Error('return without fix');
        endReturn();
        rx("SYS_ENV_NONE");
        if (fieldEl("dew").textContent!=="No reading") throw Error("stale climate");
        if (!fieldEl("course-needle").classList.contains("hidden") || !fieldEl("sky-row").classList.contains("hidden")) throw Error("stale GNSS");
        if (!fieldEl("rescue-pos").textContent.includes("Last known"))
          throw Error("stale fix");
        rx("SYS_CAPS:mt|med");
        rx("SYS_NODE:!00000001|Ana|ANA|4|14|1|0||");
        startDirectMessage("!00000001");
        await sendQuick("OK");
        if (!lines.includes("/dm !00000001 OK")) throw Error("legacy");
      });
      await p.evaluate(async () => {
        const assert=(ok,why)=>{if(!ok)throw Error(why)};
        // A delayed initial read must not overwrite edits or cause blank writes.
        openMedical(true);
        const input=document.getElementById("med-4");
        input.value="Test 1234";
        input.dispatchEvent(new Event("input",{bubbles:true}));
        rx("SYS_MED:4:old");
        assert(input.value==="Test 1234","delayed medical read overwrote draft");
        const from=lines.length;
        const waitRead=async()=>{
          for(let i=0;i<80 && !medCheck;i++)await new Promise(r=>setTimeout(r,10));
          assert(medCheck,"no medical read-back requested");
        };
        let saving=saveMedical();
        await waitRead();
        rx("SYS_MED:4:Test 1234");
        rx("SYS_MED_END");
        await saving;
        assert(!fieldEl("med-open").classList.contains("hidden"),"incomplete read accepted");
        saving=saveMedical();
        await waitRead();
        ["Alex","A+","Test","Example","Test 1234"].forEach((value,i)=>rx("SYS_MED:"+i+":"+value));
        rx("SYS_MED_END");
        await saving;
        assert(fieldEl("med-open").classList.contains("hidden"),"complete read rejected");
        assert(!lines.slice(from).some(x=>/^CMD_MED:[0-3]:/.test(x)),"untouched medical field sent");
        assert(!lines.includes("CMD_MEDSHOW"),"unexpected public display");
        assert(compareVersions("02.01.27.9","02.01.27.10")===-1,"build comparison");
        rx("SYS_VER:02.01.27.9");
        rx("SYS_OTASLOT:1|1966080|2");
        rx("SYS_BUF:120");
        const realFetch=window.fetch, visited=[];
        const meta={version:"02.01.27.11",app_size:1890608,app_sha256:"a".repeat(64)};
        siteFirmware={...meta,version:"02.01.27.9"};
        window.fetch=async (u,o)=>{
          visited.push(u);
          if(String(u).includes("github.io"))throw Error("offline");
          return o.method==="HEAD"?new Response(null,{status:200}):new Response(JSON.stringify(meta));
        };
        try {
          await updateFromSite();
          assert(pendingFirmware?.version===meta.version,"stale manifest");
          assert(visited.some(u=>u.includes("workers.dev")),"metadata fallback");
          assert(pendingFirmware.url.endsWith("/aaaaaaaaaaaa.bin"),"unversioned image");
          assert(pendingFirmware.url.includes("workers.dev"),"failed to use mirror");
          fieldEl("confirm-btn").click();
          fieldEl("wifi-ssid").value="Test";
          fieldEl("wifi-pass").value="";
          await startWifiUpdate();
          assert(lines.some(x=>x.startsWith("CMD_WOTA2N:")),"network frame");
          assert(lines.some(x=>x.startsWith("CMD_WOTA2:") && x.endsWith(meta.app_sha256)),"digest frame");
          rx("SYS_WOTA_SIZE:1890608");
          rx("SYS_WOTA:0");
          assert(fieldEl("ota-name").innerText.includes("first data"),"misleading 0%");
          rx("SYS_WOTA:5");
          assert(ota.total===1890608 && ota.pct===5,"BLE progress parsing");
          armOtaTimeout(1);
          await new Promise(r=>setTimeout(r,50));
          assert(ota && !lines.includes("CMD_WOTAABORT"),"silent transfer was aborted");
          assert(!lines.includes("CMD_WOTA?"),"status query sent to v2");
          closeOtaBar();
          rx("SYS_OTASLOT:1|1966080|3");
          pendingFirmware.protocol=3;
          const frameStart=lines.length;
          const sending=startWifiUpdate();
          await new Promise(r=>setTimeout(r,50));
          assert(lines.slice(frameStart).some(x=>x.startsWith("CMD_WOTA2N:")),"network frame missing");
          assert(!lines.slice(frameStart).some(x=>x.startsWith("CMD_WOTA2:")),"started before ACK");
          armOtaTimeout(1);
          await new Promise(r=>setTimeout(r,50));
          assert(lines.includes("CMD_WOTA?"),"missing recovery query");
          rx("SYS_WOTA_NETOK");
          await sending;
          assert(lines.slice(frameStart).filter(x=>x.startsWith("CMD_WOTA2:")).length===1,"start frame");
          rx("SYS_WOTA_STATE:joining");
          assert(ota.phase==="joining","network stage");
          rx("SYS_WOTA_STATE:downloading");
          assert(ota.phase==="server","server stage");
          rx("SYS_WOTA_STATE:clearing space");
          assert(ota.phase==="flash","flash stage");
          rx("SYS_WOTA_BYTES:8192|1890608");
          assert(ota.bytes===8192 && fieldEl("ota-detail").textContent.includes("8192"),"sub-percent recovery");
          rx("SYS_WOTA_BYTES:200000|1890608");
          rx("SYS_WOTA_BYTES:400000|100000");
          assert(ota.bytes===200000 && ota.pct===10,"byte count validation");
          rx("SYS_WOTA:100");
          assert(!ota.expectReboot,"premature verification");
          rx("SYS_WOTA_DONE");
          assert(ota.expectReboot,"verified stage");
          closeOtaBar();
          rx("SYS_OTASLOT:1|1966080|2");
          pendingFirmware.protocol=2;
          await startWifiUpdate();
          rx("SYS_WOTA:0");
          ota.advanced-=61000;
          rx("SYS_WOTA:0");
          await new Promise(r=>setTimeout(r,50));
          assert(!ota && retryImageUrl.includes("workers.dev"),"stall timeout did not offer alternate host");
          window.fetch=async()=>new Response(null,{status:200});
          assert((await checkPublishedImage(meta)).url.includes("github.io"),"wrong retry order");
          retryImageUrl=siteUrl("aaaaaaaaaaaa.bin");
          assert((await checkPublishedImage(meta)).url.includes("workers.dev"),"server retry ignored");
          retryImageUrl="";
        } finally {window.fetch=realFetch;}
      });
      await p.evaluate(() => {
        ota = { pct: 0 };
        noteOtaSize(1024000);
        ota.dlStart -= 5000;
        noteOtaProgress(50);
        noteOtaProgress(NaN);
        noteOtaProgress(10);
        const status = () => document.getElementById("ota-name").innerText;
        if (ota.pct !== 50 || !status().includes("KiB/s")) throw Error(status());
        noteOtaProgress(100);
        if (!status().includes("Checking")) throw Error(status());
        otaOnLinkLost();
        if (ota.expectReboot) throw Error("unverified image marked ready");
        clearTimeout(ota.timer);
        ota = null;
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
