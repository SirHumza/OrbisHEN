/* orbisHEN web host -- launcher.
 *
 * Jobs:
 *   1. read the console firmware from the user agent;
 *   2. show whether this host has a kernel stage for it;
 *   3. take a supported PS4 to the run page -- automatically after a short
 *      countdown, or immediately when the button is pressed.
 *
 * The run page is reached by a real navigation, because jb.js arms the
 * exploit only when it was loaded from this page. A restored tab cannot fire
 * the chain with nobody watching.
 */

var RUN_URL = "jb.html?log=1&afterglow=run&payload=orbishen.bin";
var RUN_URL_900 = "9.00/index.html";

/* The kernel stages shipped with this host. Keep in step with SUPPORTED in
 * jb.js and with the tables in ps4_offsets.js. */
var SUPPORTED = [
  "14.02", "14.00",
  "13.52", "13.50", "13.04", "13.02", "13.00",
  "12.52", "12.50", "12.02", "12.00",
  "9.00",
];

var AUTO_SECONDS = 4;
var CACHE_WAIT_MS = 9000;

var btn = document.getElementById("launchBtn");
var fwValue = document.getElementById("fwValue");
var fwNote = document.getElementById("fwNote");
var fwPill = document.getElementById("fwPill");
var launchNote = document.getElementById("launchNote");
var autoNote = document.getElementById("autoNote");

var canRun = false;
var autoEligible = false;
var runUrl = RUN_URL;
var countdownTimer = null;
var countdown = AUTO_SECONDS;
var gone = false;

/* ?auto=0 keeps the page still: handy for screenshots and for people who
 * would rather choose the moment themselves. */
var AUTO = !/(?:^|[?&])auto=0(?:&|$)/.test(location.search || "");

function setPill(text, cls) {
  fwPill.textContent = text;
  fwPill.className = "pill " + cls;
}

function parseFirmware(ua) {
  var m = /PlayStation\s+4[\/ ](\d+)\.(\d+)/.exec(ua);
  if (!m) return null;
  return { major: parseInt(m[1], 10), minor: m[2], key: m[1] + "." + m[2] };
}

function firmwareNumber(fw) {
  return fw.major * 100 + parseInt(fw.minor, 10);
}

function stopCountdown() {
  if (countdownTimer) {
    clearInterval(countdownTimer);
    countdownTimer = null;
  }
}

function beginCountdown() {
  if (!autoEligible || gone) return;

  countdown = AUTO_SECONDS;
  autoNote.textContent = "Starting automatically in " + countdown + "\u2026";

  countdownTimer = setInterval(function () {
    if (gone) {
      stopCountdown();
      return;
    }

    countdown--;
    if (countdown <= 0) {
      stopCountdown();
      go();
      return;
    }

    autoNote.textContent = "Starting automatically in " + countdown + "\u2026";
  }, 1000);
}

/* Application Cache is optional, but on the PS4 it is what makes the host
 * work offline. Let a first download finish before navigating away. A slow
 * connection is not allowed to hold the launch forever. */
function startWhenReady() {
  if (!autoEligible) return;

  if (!AUTO) {
    autoNote.textContent = "Automatic start is off \u2014 press START orbisHEN.";
    return;
  }

  var appCache = null;
  try { appCache = window.applicationCache || null; } catch (e) {}

  var startedAt = Date.now();

  function check() {
    if (gone) return;

    var status = -1;
    try { status = appCache ? appCache.status : -1; } catch (e) {}

    /* 2 = CHECKING, 3 = DOWNLOADING. 4 = UPDATEREADY is handled by the swap
     * listener below, which reloads into the new copy. */
    if ((status === 2 || status === 3) && Date.now() - startedAt < CACHE_WAIT_MS) {
      autoNote.textContent = "Caching the host for offline use\u2026";
      setTimeout(check, 350);
      return;
    }

    beginCountdown();
  }

  check();
}

function detect() {
  var ua = "";
  try { ua = navigator.userAgent || ""; } catch (e) {}

  var fw = parseFirmware(ua);

  if (!fw) {
    fwValue.textContent = "Not a PS4";
    fwNote.textContent =
      "Open this page in the PS4 browser to run orbisHEN. Nothing runs from a computer.";
    setPill("DESKTOP", "pill-wait");
    launchNote.textContent =
      "This is the host page. The exploit only runs on a PS4.";
    autoNote.textContent = "Type this address into your console\u2019s browser.";
    if (btn) {
      btn.disabled = true;
      btn.innerHTML = '<span class="launch-label">OPEN ON PS4</span>';
    }
    return;
  }

  fwValue.textContent = "Firmware " + fw.key;
  var supported = SUPPORTED.indexOf(fw.key) >= 0;

  if (supported) {
    canRun = true;
    autoEligible = true;
    runUrl = fw.key === "9.00" ? RUN_URL_900 : RUN_URL;
    fwNote.textContent = fw.key === "9.00"
      ? "Covered by the PSFree + Lapse kernel stage. Ready to launch."
      : "Covered by the afterglow kernel stage. Ready to launch.";
    setPill("SUPPORTED", "pill-ok");
    launchNote.textContent =
      "Press X now, or let it start on its own. Keep this tab open while it runs.";

    /* Put controller focus on the big button so pressing X starts the chain
     * immediately instead of hunting for it with the d-pad. */
    try { btn.focus(); } catch (e) {}

    startWhenReady();
    return;
  }

  var n = firmwareNumber(fw);

  if (n > 1402) {
    var newer = fw.key === "14.04" ? "14.04" : "Firmware " + fw.key;
    fwNote.textContent =
      newer + " is newer than the latest public browser chain (14.02). No public jailbreak exists for it yet.";
    setPill("NO CHAIN", "pill-bad");
    launchNote.textContent =
      "This host will not touch your console. Do not update expecting a jailbreak.";
    if (btn) {
      btn.disabled = true;
      btn.innerHTML = '<span class="launch-label">NOT SUPPORTED</span>';
    }
    return;
  }

  if (n < 1200) {
    fwNote.textContent =
      "This host covers PS4 9.00 and 12.00 \u2013 14.02. Your firmware needs a different exploit chain.";
    setPill("NOT COVERED", "pill-warn");
    launchNote.textContent =
      "Nothing will run here. Use a host built for your firmware.";
    if (btn) {
      btn.disabled = true;
      btn.innerHTML = '<span class="launch-label">NOT SUPPORTED</span>';
    }
    return;
  }

  fwNote.textContent =
    "This exact firmware is not in the host\u2019s kernel offset table.";
  setPill("NOT COVERED", "pill-warn");
  launchNote.textContent =
    "Nothing will run on this firmware. Supported: 9.00 and 12.00 \u2013 14.02.";
  if (btn) {
    btn.disabled = true;
    btn.innerHTML = '<span class="launch-label">NOT SUPPORTED</span>';
  }
}

function go() {
  if (gone || !canRun) return;

  gone = true;
  stopCountdown();

  try {
    btn.disabled = true;
    btn.innerHTML = '<span class="launch-label">STARTING\u2026</span>';
    fwNote.textContent =
      "Running the exploit chain \u2014 do not close the browser.";
    launchNote.textContent =
      "orbisHEN is loading. This tab may close when ShellUI restarts.";
    autoNote.textContent = "";
  } catch (e) {}

  location.href = runUrl;
}

/* An updated offline copy is better than an old one. Swap it in before the
 * run, with a guard so a reload loop cannot start. */
var SWAP_KEY = "orbishen.swapped";
(function watchCache() {
  var appCache = null;
  try { appCache = window.applicationCache || null; } catch (e) {}
  if (!appCache) return;

  try {
    appCache.addEventListener("updateready", function () {
      var last = 0;
      try { last = parseInt(sessionStorage.getItem(SWAP_KEY) || "0", 10) || 0; } catch (e) {}
      if (Date.now() - last < 10000) return;
      try { sessionStorage.setItem(SWAP_KEY, String(Date.now())); } catch (e) {}
      try { appCache.swapCache(); } catch (e) {}
      location.reload();
    }, false);
  } catch (e) {}
})();

if (btn) btn.addEventListener("click", go, false);
detect();
