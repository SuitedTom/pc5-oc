/* The two pages a QR code opens share this: the file chosen shows before it is sent. t() is
 * PC5's language, put before the page's script by phone_respond_page (pc5_web_localize.h). */
const $ = id => document.getElementById(id);
const I = { pic: '<svg viewBox="0 0 24 24"><rect x="3" y="4" width="18" height="16" rx="2.5"/><circle cx="8.5" cy="9.5" r="1.6"/><path d="M4 18l5.5-5 3.5 3 3.5-3.5L21 17"/></svg>',
  cover: '<svg viewBox="0 0 24 24"><rect x="5.5" y="3" width="13" height="18" rx="2.5"/><path d="M9 17h6"/></svg>', film: '<svg viewBox="0 0 24 24"><rect x="3" y="5" width="18" height="14" rx="2.5"/><path d="M10.5 9.5v5l4-2.5z"/></svg>',
  load: '<svg viewBox="0 0 24 24"><path d="M12 3.5a8.5 8.5 0 1 1-8.5 8.5"/></svg>', note: '<svg viewBox="0 0 24 24"><path d="M9 18V6l10-2v12"/><circle cx="6.5" cy="18" r="2.5"/><circle cx="16.5" cy="16" r="2.5"/></svg>', tile: '<svg viewBox="0 0 24 24"><rect x="4" y="4" width="16" height="16" rx="4"/></svg>' };
/* kind: what PC5 calls it in the upload's address (pc5_web.h) */
const KINDS = [[0, "Cover", "cover"], [1, "Background image", "pic"], [6, "Loading screen", "load"], [2, "Tile picture", "tile"], [4, "Background video", "film"], [3, "Library music", "note"]];
const IMG = [".jpg,.jpeg,.png", "JPEG or PNG up to 20 MiB. HEIC is not supported."];
const TAKES = { 3: [".mp3,.wav", "MP3 or PCM16 WAV, up to 512 MiB."], 4: [".mp4,.mov", "H.264 MP4/MOV up to 1080p / 60 fps, 1 GiB. Audio is ignored."] };
const takes = k => TAKES[k] || IMG, iconOf = k => I[KINDS.find(x => x[0] === k)[2]];
const mb = n => n < 1048576 ? Math.ceil(n / 1024) + " KB" : (n / 1048576).toFixed(1) + " MB";
let kind = 0, file = null, link = "", xhr = null;
function say(text, how) { $("status").textContent = text; $("status").className = "say " + (how || "dim"); }
function pick(f) {
  if (link) URL.revokeObjectURL(link);
  link = ""; file = f || null;
  const box = $("thumb");
  $("pick").classList.toggle("has", !!file);
  box.innerHTML = iconOf(kind);
  $("fname").textContent = file ? file.name : t("Choose a file");
  $("fhelp").textContent = file ? mb(file.size) : t(takes(kind)[1]);
  if (file && kind !== 3) {
    const e = document.createElement(kind === 4 ? "video" : "img");
    if (kind === 4) { e.muted = true; e.playsInline = true; }
    link = URL.createObjectURL(file); e.src = link; box.replaceChildren(e);
  }
  $("file").accept = takes(kind)[0];
  ready();
}
function chosen() {
  const f = $("file").files[0];
  if (!f) return;
  if (!takes(kind)[0].split(",").includes(f.name.slice(f.name.lastIndexOf(".")).toLowerCase())) { pick(null); say(t("Choose a supported file type."), "bad"); return; }
  say(""); pick(f);
}
function lock(on) { $("send").hidden = on; $("cancel").hidden = !on; $("file").disabled = on; for (const b of document.querySelectorAll(".strip button,.kinds button")) b.disabled = on; if (!on) ready(); }
function upload(url, done) {
  const bar = $("progress"); bar.hidden = false; bar.value = 0; lock(true);
  xhr = new XMLHttpRequest(); xhr.open("PUT", url);
  xhr.upload.onprogress = e => { if (e.lengthComputable) { bar.value = e.loaded / e.total; say(t("Uploading…") + " " + Math.floor(e.loaded / e.total * 100) + "%"); } };
  const end = (text, how) => { bar.hidden = true; lock(false); say(text, how); };
  xhr.onload = () => { if (xhr.status === 201) { bar.hidden = true; done(end); } else end(xhr.responseText, "bad"); };
  xhr.onerror = () => end(t("Upload failed. Check your connection."), "bad");
  xhr.onabort = () => end(t("Cancelled. Your previous selection was kept."));
  xhr.send(file);
}
$("file").onchange = chosen;
$("cancel").onclick = () => xhr && xhr.abort();
