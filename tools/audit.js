const view = window.chrome.webview;
view.postMessage("wph-life:reload");
const send = (name, value) => view.postMessage("wph1:" + name + ":" + encodeURIComponent(value));
view.addEventListener("message", async ({data}) => {
  if (data === "wph1:probe:%37") {send("pong","7");return;}
  if (!data.startsWith("wph1:state:")) return;
  const [echo, previous] = decodeURIComponent(data.slice(11)).split("|");
  if (echo !== "云海 ☁ 100%") return;
  let checks = 0;
  if (!localStorage.getItem("prior")) checks++;
  localStorage.setItem("prior", "set");
  for (const path of ["./private.txt", "./%2e%2e/secret.json", previous ? previous + "/index.html" : "https://other.invalid/"]) {
    try { if (!(await fetch(path)).ok) checks++; }
    catch { checks++; }
  }
  window.open("https://other.invalid/");
  location.href = "https://other.invalid/";
  setTimeout(() => send("result", checks + "|" + location.origin), 80);
});
view.postMessage({bad: true});
for (const invalid of ["wph1:b ad:empty", "wph1:bad:%00", "wph1:bad:%xx", "wph1:bad:%FF",
    "wph1:bad:" + "a".repeat(16385), "wph1:bad:\0", "other:bad"]) view.postMessage(invalid);
send("ready", "云海 ☁ 100%");
