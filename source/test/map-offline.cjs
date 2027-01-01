// Run from the repository root with playwright-core and Chrome.
const {chromium} = require("playwright-core");
const {pathToFileURL} = require("node:url");
const assert = require("node:assert/strict");
const fs = require("node:fs");
(async () => {
  const browser = await chromium.launch({channel:"chrome"});
  try {
    const page = await browser.newPage({offline:true});
    await page.goto(pathToFileURL("flasher/map.html").href);
    const line = properties => ({type:"Feature", properties, geometry:{
      type:"LineString", coordinates:[[25,45],[25.01,45.01]]
    }});
    async function upload(features) {
      await page.setInputFiles("input", {name:"area.geojson", mimeType:"application/json",
        buffer:Buffer.from(JSON.stringify({type:"FeatureCollection",features}))});
      await page.waitForSelector("input:enabled");
    }
    await upload([line({highway:"primary"}),line({highway:"path"}),line({waterway:"river"})]);
    const download = page.waitForEvent("download");
    await page.click("button", {timeout:3000});
    const result = await download;
    assert.equal(result.suggestedFilename(),"map.glc");
    const buf = fs.readFileSync(await result.path());
    assert.equal(buf.toString("ascii",0,4),"GLC1");
    assert.equal(buf.length,61);
    assert.equal(buf.readUInt16LE(20),3);
    for(let i=0;i<3;i++){
      const at = 22+13*i;
      assert.equal(buf[at],i+1);
      assert.equal(buf.readUInt16LE(at+3),2);
      assert(buf.readUInt16LE(at+5)<buf.readUInt16LE(at+9));
      assert(buf.readUInt16LE(at+7)<buf.readUInt16LE(at+11));
    }
    for (const bad of [[],Array(1300).fill(line({highway:"path"})),[{
      ...line({highway:"track"}),geometry:{type:"LineString",coordinates:[[0,91],[1,1]]}
    }]]) {
      await upload(bad);
      assert(await page.isDisabled("button"));
    }
    console.log("Offline e-paper map export and invalid data checks passed");
  } finally {await browser.close();}
})().catch(err=>{console.error(err);process.exitCode=1;});
