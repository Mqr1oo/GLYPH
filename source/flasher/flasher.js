// flasher.js - serial console for the installer, and the "this page will
// write" box filled from firmware.json.

let port;
let reader;
let inputDone;
let outputStream;
let outputDone;

const terminal = document.getElementById('terminal');
const btnConnect = document.getElementById('btn-connect');
const btnConnectText = document.getElementById('btn-connect-text');
const statusIndicator = document.getElementById('status-indicator');
const inputField = document.getElementById('serial-input');
const btnSend = document.getElementById('btn-send');
const btnClear = document.getElementById('btn-clear');


if (!("serial" in navigator)) {
    terminal.innerHTML = "<span class='text-red-500'>Error: Web Serial API is not supported in this browser.\nPlease use Chrome, Edge, or Opera.</span>";
    btnConnect.disabled = true;
}


btnConnect.addEventListener('click', async () => {
    if (port) {
        await disconnect();
    } else {
        await connect();
    }
});

async function connect() {
    try {

        port = await navigator.serial.requestPort();
        await port.open({ baudRate: 115200 });

        btnConnectText.innerText = "Disconnect";
        btnConnect.classList.replace('bg-slate-800', 'bg-red-900/50');
        btnConnect.classList.replace('hover:bg-slate-700', 'hover:bg-red-800/50');
        btnConnect.classList.replace('border-slate-700', 'border-red-900');
        statusIndicator.classList.replace('bg-slate-500', 'bg-green-500');
        statusIndicator.classList.add('animate-pulse');

        inputField.disabled = false;
        btnSend.disabled = false;
        terminal.innerText = "";
        appendTerminal("--- CONECTAT LA DISPOZITIV ---\n", "text-green-500");


        const encoder = new TextEncoderStream();
        outputDone = encoder.readable.pipeTo(port.writable);
        outputStream = encoder.writable.getWriter();

        readLoop();
    } catch (err) {
        console.error('Eroare conectare serial:', err);
        appendTerminal(`\nEroare: ${err.message}\n`, "text-red-500");
    }
}

async function disconnect() {
    if (reader) {
        await reader.cancel();
        inputDone.catch(() => {});
        reader = null;
        inputDone = null;
    }
    if (outputStream) {
        await outputStream.close();
        await outputDone;
        outputStream = null;
        outputDone = null;
    }
    if (port) {
        await port.close();
        port = null;
    }

    btnConnectText.innerText = "Connect Serial";
    btnConnect.classList.replace('bg-red-900/50', 'bg-slate-800');
    btnConnect.classList.replace('hover:bg-red-800/50', 'hover:bg-slate-700');
    btnConnect.classList.replace('border-red-900', 'border-slate-700');
    statusIndicator.classList.replace('bg-green-500', 'bg-slate-500');
    statusIndicator.classList.remove('animate-pulse');

    inputField.disabled = true;
    btnSend.disabled = true;
    appendTerminal("\n--- DECONECTAT ---\n", "text-yellow-500");
}

async function readLoop() {
    const decoder = new TextDecoderStream();
    inputDone = port.readable.pipeTo(decoder.writable);
    reader = decoder.readable.getReader();

    try {
        while (true) {
            const { value, done } = await reader.read();
            if (value) {
                appendTerminal(value);
            }
            if (done) {
                console.log('[readLoop] DONE', done);
                reader.releaseLock();
                break;
            }
        }
    } catch (error) {
        console.error('[readLoop] Eroare:', error);
    } finally {
        await disconnect();
    }
}
async function sendData() {
    if (!outputStream) return;
    const text = inputField.value;
    if (text === "") return;

    try {

        await outputStream.write(text + "\n");
        appendTerminal(`> ${text}\n`, "text-slate-400");
        inputField.value = "";
    } catch (err) {
        console.error("Eroare la scriere:", err);
    }
}

btnSend.addEventListener('click', sendData);
inputField.addEventListener('keypress', (e) => {
    if (e.key === 'Enter') sendData();
});


btnClear.addEventListener('click', () => {
    terminal.innerText = "";
});


function appendTerminal(text, colorClass = "") {
    const span = document.createElement('span');
    if (colorClass) span.className = colorClass;
    span.textContent = text;
    terminal.appendChild(span);

    terminal.scrollTop = terminal.scrollHeight;
}

// Arata ce compilare e publicata, langa butonul care o scrie. Daca ai compilat
// acum si numarul de aici nu s-a schimbat, inseamna ca binarul de pe site inca
// nu a fost inlocuit - ruleaza flasher/publish.py.
(async function () {
  const box = document.getElementById('build-info');
  if (!box) return;
  const esc = (t) => String(t).replace(/[&<>"]/g, c =>
      ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
  try {
    const r = await fetch('firmware.json', { cache: 'no-store' });
    if (!r.ok) throw new Error('HTTP ' + r.status);
    const m = await r.json();
    const kb = (n) => n ? Math.round(n / 1024) + ' KB' : '--';
    // "2026-09-7" is not ISO 8601: Safari reads it as NaN and Chrome as local
    // rather than UTC time. Parse the three numbers ourselves.
    const builtAt = (() => {
      const p = String(m.built || '').match(/^(\d{4})-(\d{1,2})-(\d{1,2})$/);
      return p ? Date.UTC(+p[1], +p[2] - 1, +p[3]) : NaN;
    })();
    const age = (() => {
      const d = builtAt;
      if (isNaN(d)) return '';
      const days = Math.floor((Date.now() - d) / 86400000);
      if (days < 1)  return 'today';
      if (days === 1) return 'yesterday';
      return days + ' days ago';
    })();
    const stale = (() => {
      const d = builtAt;
      return !isNaN(d) && (Date.now() - d) > 14 * 86400000;
    })();
    box.innerHTML =
        '<div class="flex justify-between gap-4 py-1"><span>Version</span>'
      + '<b class="text-slate-200">' + esc(m.version || '--') + '</b></div>'
      + '<div class="flex justify-between gap-4 py-1"><span>Built</span>'
      + '<b class="' + (stale ? 'text-amber-400' : 'text-slate-200') + '">'
      + esc(m.built || '--') + (age ? ' · ' + age : '') + '</b></div>'
      + '<div class="flex justify-between gap-4 py-1"><span>Size</span>'
      + '<b class="text-slate-200">' + kb(m.size) + '</b></div>'
      + (stale
          ? '<div class="mt-3 text-amber-400 text-xs leading-relaxed">This is what '
          + 'will be written &mdash; not whatever you last compiled. If you just '
          + 'built a new version, publish it first (<code>python flasher/publish.py &lt;build folder&gt;</code>), '
          + 'or flash straight from your build folder.</div>'
          : '');
  } catch (e) {
    box.innerHTML = '<span class="text-amber-400">Could not read firmware.json ('
                  + esc(e.message || e) + '). The button still writes firmware.bin.</span>';
  }
})();
