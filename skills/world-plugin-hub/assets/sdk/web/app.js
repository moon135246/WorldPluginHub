const field = document.querySelector("input");
const button = document.querySelector("button");
const statusText = document.querySelector("#status");
const output = document.querySelector("output");
let connected = false;
let pending = false;
let status = "connecting";
const messages = {
  connecting: ["正在连接插件…", "Connecting…"],
  saved: ["插件已保存", "Saved"],
  loaded: ["已从插件读取", "Loaded"],
  offline: ["请从 World Plugin Hub 打开此页", "Open this page in World Plugin Hub"],
  saving: ["正在保存…", "Saving…"],
  failed: ["发送失败", "Could not send"]
};
function updateStatus(next) {
  status = next;
  statusText.textContent = messages[next][wph.language === "en" ? 1 : 0];
}
wph.onLanguageChange(lang => {
  const en = lang === "en";
  document.documentElement.lang = en ? "en" : "zh-CN";
  document.title = en ? "Field notes" : "网页手记";
  document.querySelector("h1").textContent = en ? "Observation log" : "观测手记";
  document.querySelector("p").textContent = en
    ? "Your note stays available for this game session, even if you switch pages."
    : "输入一条记录，切换页面后仍可在本次游戏中查看。";
  document.querySelector("label").textContent = en ? "Note" : "手记内容";
  button.textContent = en ? "Save note" : "保存手记";
  updateStatus(status); // Keep the current draft and its unload guard intact.
});
field.disabled = true;
field.addEventListener("beforeinput", () => wph.setCanUnload(false));
field.addEventListener("input", () => wph.setCanUnload(!pending && field.value === output.textContent));

wph.onMessage((name, value) => {
  if (name !== "state") return;
  updateStatus(connected ? "saved" : "loaded");
  connected = true;
  pending = false;
  field.disabled = button.disabled = false;
  field.value = output.textContent = value;
  wph.setCanUnload(true);
});
if (!wph.send("ready")) updateStatus("offline");

document.querySelector("form").addEventListener("submit", event => {
  event.preventDefault();
  if (!connected || !field.value.trim()) return;
  wph.setCanUnload(false);
  pending = wph.send("save", field.value.trim());
  field.disabled = button.disabled = pending;
  updateStatus(pending ? "saving" : "failed");
});
