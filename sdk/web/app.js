const field = document.querySelector("input");
const button = document.querySelector("button");
const statusText = document.querySelector("#status");
const output = document.querySelector("output");
let connected = false;
let pending = false;
field.disabled = true;
field.addEventListener("beforeinput", () => wph.setCanUnload(false));
field.addEventListener("input", () => wph.setCanUnload(!pending && field.value === output.textContent));

wph.onMessage((name, value) => {
  if (name !== "state") return;
  statusText.textContent = connected ? "插件已保存" : "已从插件读取";
  connected = true;
  pending = false;
  field.disabled = button.disabled = false;
  field.value = output.textContent = value;
  wph.setCanUnload(true);
});
if (!wph.send("ready")) statusText.textContent = "请从 World Plugin Hub 打开此页";

document.querySelector("form").addEventListener("submit", event => {
  event.preventDefault();
  if (!connected || !field.value.trim()) return;
  wph.setCanUnload(false);
  pending = wph.send("save", field.value.trim());
  field.disabled = button.disabled = pending;
  statusText.textContent = pending ? "正在保存…" : "发送失败";
});
