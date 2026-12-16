/* ui_chain.js -- Gematria startup sequence.
 *
 * Schwung contract: globalThis.chain_ui = { init, tick, onMidi }.
 * It must NOT touch globalThis.init or globalThis.tick.
 *
 * Frames come from src/startup/*.png, shipped beside this file at 128x64.
 * Each stage cross-dissolves into the next. The hourglass stage adds a polar
 * vortex: the sampling angle is offset by radius and time, so sand and smoke
 * curl inward while the moon frame closes over them and the panel appears.
 * No ffmpeg -- the Move has no video pipeline, so this is per-pixel arithmetic.
 */
(function () {
  var W = 128, H = 64;
  var SEQ = [
    { f: "pyramid-eye.png",    ms: 1200 },
    { f: "ankh.png",           ms:  900 },
    { f: "anubis.png",         ms:  900 },
    { f: "tree.png",           ms:  900 },
    { f: "hourglass.png",      ms: 1100, vortex: 0.0 },
    { f: "smoke-hourglass.png",ms: 1400, vortex: 0.6 },
    { f: "moon-smoke.png",     ms: 1600, vortex: 1.0 }
  ];
  var XF = 420;                 /* cross-dissolve, ms */
  var img = [], ready = 0, i = 0, t = 0, done = false, off = null, offc = null;

  function load(base) {
    for (var k = 0; k < SEQ.length; k++) {
      (function (k) {
        var im = new Image();
        im.onload = function () { ready++; };
        im.src = base + SEQ[k].f;
        img[k] = im;
      })(k);
    }
    off = document.createElement("canvas"); off.width = W; off.height = H;
    offc = off.getContext("2d");
  }

  /* draw frame k into the offscreen canvas, with vortex amount v */
  function blit(k, v) {
    offc.fillStyle = "#000"; offc.fillRect(0, 0, W, H);
    var src = img[k];
    if (!src || !src.complete || !src.naturalWidth) return;
    if (v <= 0.001) { offc.drawImage(src, 0, 0, W, H); return; }

    /* polar vortex around the hourglass waist, angle offset by radius + time */
    var cx = W / 2, cy = H / 2, theta = t * 0.004 * v, pull = 1.0 - 0.35 * v;
    for (var y = 0; y < H; y++) {
      for (var x = 0; x < W; x++) {
        var dx = x - cx, dy = y - cy;
        var r = Math.sqrt(dx * dx + dy * dy) + 0.0001;
        var a = Math.atan2(dy, dx) + theta * (1.0 - r / 64);
        var rr = r * pull;
        var sx = cx + rr * Math.cos(a), sy = cy + rr * Math.sin(a);
        if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
        offc.drawImage(src, sx | 0, sy | 0, 1, 1, x, y, 1, 1);
      }
    }
  }

  function render(ctx) {
    ctx.fillStyle = "#000";
    ctx.fillRect(0, 0, W, H);
    if (done) { ctx.fillStyle = "#fff"; ctx.font = "8px monospace"; ctx.fillText("GEMATRIA", 40, H - 4); return; }
    if (ready < SEQ.length) return;

    var cur = SEQ[i], nx = SEQ[i + 1];
    var v = cur.vortex || 0.0;
    blit(i, v);
    var left = cur.ms - t;
    if (nx && left < XF) {
      var a = 1.0 - left / XF;          /* 0 -> 1 across the dissolve */
      ctx.globalAlpha = a;
      blit(i + 1, nx.vortex || 0.0);
      ctx.globalAlpha = 1.0;
      /* the outgoing frame sits under the incoming one */
      ctx.drawImage(off, 0, 0);
      ctx.globalAlpha = 1.0 - a;
      blit(i, v);
      ctx.globalAlpha = 1.0;
      ctx.drawImage(off, 0, 0);
      ctx.globalAlpha = a;
      ctx.drawImage(off, 0, 0);
      ctx.globalAlpha = 1.0;
      return;
    }
    ctx.drawImage(off, 0, 0);
  }

  function step(dt) {
    if (done) return;
    t += dt;
    if (t >= SEQ[i].ms) { t = 0; i++; if (i >= SEQ.length) done = true; }
  }

  globalThis.chain_ui = {
    init: function (ctx, assets) {
      load("startup/");
      i = 0; t = 0; done = false; ready = 0;
      render(ctx);
    },
    tick: function (ctx, dt) { step(dt || 16); render(ctx); },
    onMidi: function () { done = true; }
  };
})();
