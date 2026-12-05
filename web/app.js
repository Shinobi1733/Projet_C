"use strict";

const PROFILE_KEY = "parkside.project-profile.v2";
const THEME_KEY = "parkside.theme";
const REFRESH_INTERVAL_MS = 1500;
const ACTIVE_TYPE_COUNT = 20;
const LEGACY_TYPE_COUNT = 15;
const PLATE_TYPES = {
  standard: [
    { key: "series", label: "Series (3 digits)", maxLength: 3, pattern: "[0-9]{3}", inputMode: "numeric", placeholder: "123" },
    { key: "registration", label: "Registration number (4 digits)", maxLength: 4, pattern: "[0-9]{4}", inputMode: "numeric", placeholder: "4567" }
  ],
  rental: [
    { key: "series", label: "Series (3 digits)", maxLength: 3, pattern: "[0-9]{3}", inputMode: "numeric", placeholder: "123" },
    { key: "registration", label: "Registration number (4 digits)", maxLength: 4, pattern: "[0-9]{4}", inputMode: "numeric", placeholder: "4567" }
  ],
  government: [
    { key: "ministry", label: "Ministry / state code (2 digits)", maxLength: 2, pattern: "[0-9]{2}", inputMode: "numeric", placeholder: "02" },
    { key: "registration", label: "Registration number (6 digits)", maxLength: 6, pattern: "[0-9]{6}", inputMode: "numeric", placeholder: "123456" }
  ],
  military: [
    { key: "serial", label: "Five-digit number or acronym", maxLength: 5, pattern: "[A-Za-z0-9]{1,5}", inputMode: "text", placeholder: "12345" }
  ],
  diplomatic: [
    { key: "code", label: "Diplomatic code", options: ["CD", "MD", "CMD"] },
    { key: "registration", label: "Registration digits", maxLength: 6, pattern: "[0-9]{1,6}", inputMode: "numeric", placeholder: "12345" }
  ],
  temporary: [
    { key: "serial", label: "Temporary number (5 digits)", maxLength: 5, pattern: "[0-9]{5}", inputMode: "numeric", placeholder: "12345" }
  ],
  "foreign-temporary": [
    { key: "serial", label: "Temporary number (5 digits)", maxLength: 5, pattern: "[0-9]{5}", inputMode: "numeric", placeholder: "12345" }
  ],
  dealer: [
    { key: "serial", label: "Dealer test number (5 digits)", maxLength: 5, pattern: "[0-9]{5}", inputMode: "numeric", placeholder: "12345" }
  ]
};

const $ = (selector) => document.querySelector(selector);
const setupView = $("#setup-view");
const setupForm = $("#setup-form");
const plateInputs = $("#plate-inputs");
const platePreview = $("#plate-preview");
const parkingView = $("#parking-view");
const parkingMap = $("#parking-map");
const screenError = $("#screen-error");
const statusSummary = $("#session-summary");
const statusMessage = $("#session-message");
const actionPanel = $("#session-actions");
const toast = $("#toast");
const qrDialog = $("#qr-dialog");

let profile = null;
let tree = null;
let treeNode = null;
let treePath = [];
let selectedType = null;
let refreshTimer = null;
let refreshing = false;
let refreshAgain = false;
let actionInProgress = false;
let actionNotice = "";
let toastTimer;
let vipMonthlyFee = 30;

function readProfile() {
  const saved = localStorage.getItem(PROFILE_KEY);
  if (!saved) return null;

  let value;
  try {
    value = JSON.parse(saved);
  } catch {
    throw new Error("The saved parking profile is unreadable. Clear this site's saved data and set it up again.");
  }
  if (!value || typeof value !== "object" || typeof value.uid !== "string" ||
      typeof value.plate !== "string" || !Number.isInteger(value.vt) || value.vt < 0) {
    throw new Error("The saved parking profile is incomplete. Set up your profile again.");
  }
  if (value.vt >= ACTIVE_TYPE_COUNT && value.vt < ACTIVE_TYPE_COUNT + LEGACY_TYPE_COUNT) {
    value.vt -= LEGACY_TYPE_COUNT;
  }
  return {
    ...value,
    uid: value.uid.trim(),
    plate: value.plate.trim().toUpperCase(),
    plateDisplay: typeof value.plateDisplay === "string" ? value.plateDisplay : value.plate.trim(),
    plateParts: value.plateParts && typeof value.plateParts === "object" ? value.plateParts : {},
    vip: Boolean(value.vip),
    acc: Boolean(value.acc),
    terms: Boolean(value.terms),
    pay: value.pay === "card" ? "card" : "cash",
    card: typeof value.card === "string" ? value.card.trim() : ""
  };
}

function saveProfile() {
  localStorage.setItem(PROFILE_KEY, JSON.stringify(profile));
}

function setTheme(theme) {
  const selected = theme === "dark" ? "dark" : "light";
  document.body.dataset.theme = selected;
  localStorage.setItem(THEME_KEY, selected);
  $("#theme-button").textContent = selected === "dark" ? "Light mode" : "Dark mode";
  document.querySelector('meta[name="theme-color"]').content = selected === "dark" ? "#111827" : "#f4f7fb";
}

function setConnection(online) {
  const badge = $("#connection-status");
  badge.classList.toggle("online", online);
  badge.classList.toggle("offline", !online);
  badge.innerHTML = online ? "<i></i> Live" : "<i></i> Offline";
}

function escapeText(value) {
  return String(value).replace(/[&<>"']/g, (character) => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;"
  })[character]);
}

async function api(endpoint, params = {}) {
  const query = new URLSearchParams(params);
  const queryString = query.toString();
  const response = await fetch(`/api/${endpoint}${queryString ? `?${queryString}` : ""}`, {
    cache: "no-store",
    headers: { Accept: "application/json" }
  });
  if (!response.ok) throw new Error(`The parking server returned HTTP ${response.status}.`);
  const contentType = response.headers.get("content-type") || "";
  if (!contentType.includes("application/json")) throw new Error("The parking server returned an unexpected response.");
  return response.json();
}

function profileParameters() {
  return {
    uid: profile.uid,
    plate: profile.plate,
    vt: String(profile.vt),
    acc: profile.acc ? "1" : "0",
    terms: profile.terms ? "1" : "0",
    pay: profile.pay,
    card: profile.pay === "card" ? profile.card : ""
  };
}

function updateVipOffer() {
  const label = $("#vip-offer");
  if (label) {
    label.textContent = `${money(vipMonthlyFee)} per month. A card payment method and reference are required.`;
  }
}

function showError(message) {
  screenError.textContent = message;
  screenError.hidden = !message;
}

function showToast(message) {
  toast.textContent = message;
  toast.classList.add("visible");
  window.clearTimeout(toastTimer);
  toastTimer = window.setTimeout(() => toast.classList.remove("visible"), 3200);
}

function showSetup() {
  window.clearInterval(refreshTimer);
  refreshTimer = null;
  parkingView.hidden = true;
  setupView.hidden = false;
  $("#account-label").textContent = profile ? `${profile.uid} · ${profile.plateDisplay}` : "";
  $("#user-id").value = profile?.uid || "";
  const plateType = PLATE_TYPES[profile?.plateType] ? profile.plateType : "standard";
  $("#plate-type").value = plateType;
  renderPlateInputs(plateType, profile?.plateType === plateType ? profile.plateParts : {});
  selectedType = profile ? { id: profile.vt, name: profile.vtName || "" } : null;
  if (tree) {
    treeNode = tree;
    treePath = [];
  }
  $("#accessibility").checked = profile?.acc || false;
  $("#terms").checked = profile?.terms || false;
  $("#vip").checked = profile?.vip || false;
  document.querySelector(`input[name="payment"][value="${profile?.pay || "cash"}"]`).checked = true;
  $("#card-reference").value = profile?.card || "";
  updateCardField();
  $("#setup-heading").innerHTML = profile
    ? "Update your parking profile<span>.</span>"
    : "Create your parking profile<span>.</span>";
  if (treeNode) renderTree();
}

function showParking() {
  setupView.hidden = true;
  parkingView.hidden = false;
  $("#account-label").textContent = `${profile.uid} · ${profile.plateDisplay}`;
  showError("");
  refresh();
  if (!refreshTimer) refreshTimer = window.setInterval(refresh, REFRESH_INTERVAL_MS);
}

async function loadTree() {
  const result = await api("tree");
  if (!result || typeof result !== "object" || typeof result.name !== "string" || !Array.isArray(result.children)) {
    throw new Error("The project vehicle-type tree could not be loaded.");
  }
  tree = result;
  if (!treeNode) treeNode = tree;
  setConnection(true);
  renderTree();
}

function renderTree() {
  if (!treeNode) return;
  const options = $("#tree-options");
  const currentPath = [...treePath.map((node) => node.name), treeNode.name];
  $("#tree-name").textContent = currentPath.join(" / ");
  $("#tree-back").disabled = treePath.length === 0;
  options.replaceChildren();
  treeNode.children.forEach((child) => {
    const leaf = Number.isInteger(child.id) && child.id >= 0;
    const button = document.createElement("button");
    button.type = "button";
    button.className = "tree-option";
    if (leaf) button.classList.add("tree-option-leaf");
    if (leaf && selectedType?.id === child.id) button.classList.add("is-selected");
    const name = document.createElement("span");
    name.textContent = child.name;
    const hint = document.createElement("small");
    hint.textContent = leaf ? (selectedType?.id === child.id ? "Selected" : "Select") : "Open";
    button.append(name, hint);
    button.addEventListener("click", () => {
      if (leaf) {
        selectedType = { id: child.id, name: [...currentPath, child.name].join(" / ") };
        renderTree();
      } else {
        treePath.push(treeNode);
        treeNode = child;
        renderTree();
      }
    });
    options.append(button);
  });
  $("#selected-type").textContent = selectedType
    ? `Selected: ${selectedType.name}`
    : "Choose a type from the project vehicle tree.";
}

function renderPlateInputs(type, initial = {}) {
  const fields = PLATE_TYPES[type];
  if (!fields) throw new Error("Unknown Tunisian plate type.");
  plateInputs.replaceChildren();
  fields.forEach((field) => {
    const wrapper = document.createElement("div");
    wrapper.className = "field plate-field";
    const id = `plate-${field.key}`;
    const label = document.createElement("label");
    label.htmlFor = id;
    label.append(document.createTextNode(field.label));
    const required = document.createElement("span");
    required.textContent = " *";
    label.append(required);

    const input = field.options ? document.createElement("select") : document.createElement("input");
    input.id = id;
    input.name = field.key;
    input.dataset.platePart = field.key;
    input.required = true;
    if (field.options) {
      field.options.forEach((option) => {
        const element = document.createElement("option");
        element.value = option;
        element.textContent = option;
        input.append(element);
      });
    } else {
      input.type = "text";
      input.maxLength = field.maxLength;
      input.pattern = field.pattern;
      input.inputMode = field.inputMode;
      input.autocomplete = "off";
      input.placeholder = field.placeholder;
    }
    if (initial[field.key]) input.value = initial[field.key];
    input.addEventListener("input", updatePlatePreview);
    input.addEventListener("change", updatePlatePreview);
    wrapper.append(label, input);
    plateInputs.append(wrapper);
  });
  platePreview.dataset.plateType = type;
  updatePlatePreview();
}

function readPlateParts() {
  const parts = {};
  plateInputs.querySelectorAll("[data-plate-part]").forEach((input) => {
    parts[input.dataset.platePart] = input.value.trim();
  });
  return parts;
}

function formatPlate(type, parts) {
  let plate;
  let display;
  switch (type) {
    case "standard":
      plate = `${parts.series || ""}تونس${parts.registration || ""}`;
      display = `\u2066${parts.series || "XXX"}\u2069 \u2067تونس\u2069 \u2066${parts.registration || "XXXX"}\u2069`;
      break;
    case "rental":
      plate = `${parts.series || ""}تونس${parts.registration || ""}`;
      display = `\u2066${parts.series || "XXX"}\u2069 \u2067تونس\u2069 \u2066${parts.registration || "XXXX"}\u2069`;
      break;
    case "government":
      plate = `${parts.ministry || ""}-${parts.registration || ""}`;
      display = `${parts.ministry || "XX"} - ${parts.registration || "XXXXXX"}`;
      break;
    case "military":
      plate = `MIL${(parts.serial || "").toUpperCase()}`;
      display = `🇹🇳 ${(parts.serial || "12345").toUpperCase()}`;
      break;
    case "diplomatic": {
      const arabicCodes = { CD: "سلك دبلوماسي", MD: "بعثة دبلوماسية", CMD: "رئيس بعثة دبلوماسية" };
      plate = `${parts.code || ""}${parts.registration || ""}`;
      display = `${parts.code || "CD"} ${parts.registration || "12345"} · ${arabicCodes[parts.code] || "السلك الدبلوماسي"}`;
      break;
    }
    case "temporary":
      plate = `${parts.serial || ""}تن`;
      display = `${parts.serial || "12345"} ت ن`;
      break;
    case "foreign-temporary":
      plate = `${parts.serial || ""}نت`;
      display = `${parts.serial || "12345"} ن ت`;
      break;
    case "dealer":
      plate = `${parts.serial || ""}عع`;
      display = `${parts.serial || "12345"} ع ع`;
      break;
    default:
      return null;
  }
  return { plate, display };
}

function updatePlatePreview() {
  const type = $("#plate-type").value;
  const formatted = formatPlate(type, readPlateParts());
  platePreview.dataset.plateType = type;
  platePreview.textContent = formatted?.display || "Enter plate details to preview the plate.";
}

function readSetupValues() {
  const payment = document.querySelector('input[name="payment"]:checked');
  const plateType = $("#plate-type").value;
  const plateParts = readPlateParts();
  const formattedPlate = formatPlate(plateType, plateParts);
  return {
    uid: $("#user-id").value.trim(),
    plate: formattedPlate?.plate.trim().toUpperCase().replace(/\s+/g, "") || "",
    plateDisplay: formattedPlate?.display || "",
    plateType,
    plateParts,
    vt: selectedType?.id ?? profile?.vt,
    vtName: selectedType?.name ?? profile?.vtName,
    vip: $("#vip").checked,
    acc: $("#accessibility").checked,
    terms: $("#terms").checked,
    pay: payment?.value || "cash",
    card: $("#card-reference").value.trim()
  };
}

function updateCardField() {
  const cardRequired = document.querySelector('input[name="payment"]:checked')?.value === "card";
  $("#card-field").hidden = !cardRequired;
  $("#card-reference").required = cardRequired;
}

function validateProfile(candidate) {
  if (!candidate.uid || candidate.uid.length > 15) return "Enter a user ID of 1–15 characters.";
  if (!candidate.plate || new TextEncoder().encode(candidate.plate).length > 15) return "Enter valid plate details (the normalized plate must fit in 15 bytes).";
  if (!PLATE_TYPES[candidate.plateType]) return "Choose a supported Tunisian plate type.";
  if (!Number.isInteger(candidate.vt) || candidate.vt < 0 || candidate.vt >= ACTIVE_TYPE_COUNT) {
    return "Choose your vehicle type from the project tree.";
  }
  if (candidate.vip && candidate.pay !== "card") return "Select card payment to subscribe to VIP.";
  if (candidate.pay === "card" && !candidate.card) return "Enter a card reference, not a card number.";
  return "";
}

function buildActionButton(label, endpoint, extra = {}, style = "secondary") {
  const button = document.createElement("button");
  button.type = "button";
  button.className = style === "danger" ? "danger-button" : style === "primary" ? "primary-button" : "secondary-button";
  button.textContent = label;
  button.disabled = actionInProgress;
  button.addEventListener("click", () => runAction(endpoint, extra));
  actionPanel.append(button);
  return button;
}

function renderStatus(status, grid) {
  const waiting = (status.vip_queue || 0) + (status.visitor_queue || 0);
  if (typeof status.monthly_fee === "number") vipMonthlyFee = status.monthly_fee;
  const subscribed = Boolean(status.subscribed);
  if (profile.vip !== subscribed) {
    profile.vip = subscribed;
    saveProfile();
  }
  updateVipOffer();
  $("#free-count").textContent = String(status.free ?? "—");
  $("#queue-count").textContent = String(waiting);
  actionPanel.replaceChildren();
  statusMessage.classList.remove("warning");
  renderMap(grid, status);

  if (!status.found) {
    statusSummary.textContent = `Welcome, ${profile.uid}`;
    statusMessage.textContent = `${status.free} free spaces · ${waiting} customer${waiting === 1 ? "" : "s"} waiting.`;
    buildActionButton("Sign in at the parking", "signin", profileParameters(), "primary");
    if (profile.vip) buildActionButton("Reserve a space", "reserve", profileParameters());
    const edit = document.createElement("button");
    edit.type = "button";
    edit.className = "secondary-button";
    edit.textContent = "Edit profile";
    edit.disabled = actionInProgress;
    edit.addEventListener("click", showSetup);
    actionPanel.append(edit);
    addSubscriptionButton(subscribed);
    return;
  }

  switch (status.state) {
    case "queued":
      statusSummary.textContent = `In the ${status.vip ? "VIP" : "visitor"} queue · position ${status.queue_pos}`;
      statusMessage.textContent = "The host app will admit vehicles according to the live queue.";
      buildActionButton("Leave queue", "leave", profileParameters(), "danger");
      break;
    case "searching":
    case "wrong":
      statusSummary.textContent = status.state === "wrong" ? "Choose another space" : "You can choose a space";
      statusMessage.textContent = status.state === "wrong"
        ? `Wrong-space warnings: ${status.attempts}/3 · ${Math.max(0, status.tolerance_left)} seconds remain.`
        : `Choose a free spot below. ${Math.max(0, status.tolerance_left)} seconds remain.`;
      if (status.state === "wrong") statusMessage.classList.add("warning");
      buildActionButton("Leave parking", "leave", profileParameters(), "danger");
      break;
    case "reserved":
      statusSummary.textContent = `Space ${status.space} reserved`;
      statusMessage.textContent = `Billing has started · reservation expires in ${Math.max(0, status.expires_in)} seconds · current total ${money(status.bill.amount)}.`;
      buildActionButton("I have arrived", "clockin", { plate: profile.plate }, "primary");
      buildActionButton("Cancel and leave", "leave", profileParameters(), "danger");
      break;
    case "parked":
      statusSummary.textContent = `Parked at ${status.space}`;
      statusMessage.textContent = `Stay ${duration(status.bill.seconds)} · total ${money(status.bill.amount)} · due now ${money(status.bill.due)}.`;
      buildActionButton(`Leave and pay ${money(status.bill.due)}`, "leave", profileParameters(), "primary");
      break;
    case "security":
      statusSummary.textContent = "Security assistance is required";
      statusMessage.textContent = `Security fee: ${money(status.fines)}. Ask staff for guidance or leave.`;
      statusMessage.classList.add("warning");
      buildActionButton("Park with staff guidance", "security", { ...profileParameters(), choice: "stay" }, "primary");
      buildActionButton("Pay and leave", "security", { ...profileParameters(), choice: "leave" }, "danger");
      break;
    default:
      statusSummary.textContent = "Parking status unavailable";
      statusMessage.textContent = "Refresh the map or contact the parking host.";
  }
  addSubscriptionButton(subscribed);
}

function addSubscriptionButton(subscribed) {
  const canSubscribe = profile.pay === "card" && Boolean(profile.card.trim());
  const button = buildActionButton(
    subscribed ? "Cancel VIP subscription" : canSubscribe ? `Subscribe to VIP · ${money(vipMonthlyFee)}/month` : "VIP subscription requires a card",
    subscribed ? "cancel-vip" : "subscribe",
    profileParameters(),
    subscribed ? "danger" : "secondary"
  );
  if (!subscribed && !canSubscribe) {
    button.disabled = true;
    const hint = document.createElement("small");
    hint.className = "vip-payment-hint";
    hint.textContent = "Choose card payment and add a card reference before subscribing.";
    actionPanel.append(hint);
  }
}

function money(amount) {
  return `${Number(amount || 0).toFixed(3)} TND`;
}

function duration(seconds) {
  const value = Math.max(0, Number(seconds) || 0);
  const hours = Math.floor(value / 3600);
  const minutes = Math.floor((value % 3600) / 60);
  return `${hours} h ${String(minutes).padStart(2, "0")} min`;
}

async function refresh() {
  if (!profile || parkingView.hidden) return;
  if (refreshing) {
    refreshAgain = true;
    return;
  }
  refreshing = true;
  try {
    const status = await api("status", { plate: profile.plate, uid: profile.uid });
    const grid = await api("grid", { plate: profile.plate });
    if (!Array.isArray(grid.blocks)) throw new Error("The parking server returned an invalid map.");
    setConnection(true);
    showError(actionNotice);
    renderStatus(status, grid);
    $("#refresh-indicator").textContent = "Live updates";
  } catch (error) {
    setConnection(false);
    showError(error.message || "Could not connect to the parking host. Check the Wi-Fi and try again.");
    $("#refresh-indicator").textContent = "Connection lost";
  } finally {
    refreshing = false;
    if (refreshAgain) {
      refreshAgain = false;
      refresh();
    }
  }
}

async function runAction(endpoint, extra) {
  if (actionInProgress) return;
  if (endpoint === "cancel-vip" && !window.confirm("Cancel your VIP subscription?")) return;
  actionNotice = "";
  showError("");
  actionInProgress = true;
  actionPanel.querySelectorAll("button").forEach((button) => { button.disabled = true; });
  try {
    const result = await api(endpoint, extra);
    if (!result || typeof result.ok !== "boolean") throw new Error("The parking host returned an invalid action response.");
    showToast(result.msg || (result.ok ? "Action completed." : "The action could not be completed."));
    if (result.ok && result.code === "subscribed") {
      profile.vip = true;
      vipMonthlyFee = Number(result.monthly_fee) || vipMonthlyFee;
      saveProfile();
      updateVipOffer();
    } else if (result.ok && result.code === "cancelled") {
      profile.vip = false;
      saveProfile();
      updateVipOffer();
    }
    if (!result.ok && result.code === "occupied") {
      actionNotice = "That space was just taken by another customer. The map has been refreshed; choose another free space.";
    } else if (!result.ok && result.code === "wrong") {
      actionNotice = result.msg || "That place does not match your profile. Choose another spot.";
    } else if (!result.ok && !["security"].includes(result.code)) {
      actionNotice = result.msg || "The parking host could not complete that action.";
    }
  } catch (error) {
    actionNotice = error.message || "The action failed. Check your connection and try again.";
  } finally {
    actionInProgress = false;
    await refresh();
  }
}

function renderMap(grid, status) {
  const fragment = document.createDocumentFragment();
  const canChoose = status?.found && ["searching", "wrong"].includes(status.state);
  let free = 0;

  grid.blocks.forEach((block) => {
    const section = document.createElement("section");
    section.className = "parking-block";
    const heading = document.createElement("div");
    heading.className = "block-heading";
    const title = document.createElement("strong");
    title.textContent = `Block ${block.letter}`;
    const subtitle = document.createElement("small");
    subtitle.textContent = `${block.lines} rows · ${block.cols} columns`;
    heading.append(title, subtitle);

    const cells = document.createElement("div");
    cells.className = "parking-grid";
    cells.style.gridTemplateColumns = `repeat(${block.cols}, minmax(0, 1fr))`;
    cells.style.gridTemplateRows = `repeat(${block.lines}, minmax(0, 1fr))`;
    cells.style.setProperty("--rows", block.lines);
    block.cells.forEach((space) => {
      const button = document.createElement("button");
      button.type = "button";
      button.className = "parking-space";
      const isFree = !space.busy;
      if (isFree) free++;
      if (space.mine) button.classList.add(space.wrong ? "space-wrong" : "space-mine");
      else if (space.busy) button.classList.add("space-busy");
      else if (space.k) button.classList.add(`space-${space.k}`);
      button.textContent = space.id;
      const typeName = ({
        std: "standard", vip: "VIP", acc: "accessibility", vipacc: "VIP accessibility"
      })[space.k] || "parking";
      const label = space.mine ? `your vehicle, ${space.wrong ? "wrong place" : "parked"}`
        : space.busy ? "occupied" : `${typeName}, free`;
      button.setAttribute("aria-label", `${space.id}, ${label}`);
      button.disabled = !canChoose || !isFree || actionInProgress;
      if (space.mine) {
        const detail = document.createElement("small");
        detail.textContent = space.wrong ? "Move vehicle" : "Your vehicle";
        button.append(detail);
      } else if (!space.busy && space.k !== "std") {
        const detail = document.createElement("small");
        detail.textContent = typeName;
        button.append(detail);
      }
      button.addEventListener("click", () => runAction("take", { plate: profile.plate, space: space.id }));
      cells.append(button);
    });
    section.append(heading, cells);
    fragment.append(section);
  });
  if (!grid.blocks.length) {
    const placeholder = document.createElement("p");
    placeholder.className = "map-placeholder";
    placeholder.textContent = "The host has not configured any parking blocks.";
    fragment.append(placeholder);
  }
  parkingMap.replaceChildren(fragment);
  $("#free-count").textContent = String(free);
}

function openQrDialog() {
  const target = new URL(window.location.href);
  target.hash = "";
  target.search = "";
  $("#qr-url").textContent = target.href;
  $("#qr-image").replaceChildren();
  try {
    $("#qr-image").innerHTML = qrSvg(target.href);
    const isLocal = ["localhost", "127.0.0.1", "::1"].includes(target.hostname);
    $("#qr-note").textContent = isLocal
      ? "This address only works on this computer. Open the app with its LAN address before sharing the QR code."
      : "Connect to the same Wi-Fi network before opening the link.";
    $("#qr-note").classList.toggle("warning", isLocal);
  } catch (error) {
    $("#qr-note").textContent = error.message;
    $("#qr-note").classList.add("warning");
  }
  qrDialog.showModal();
}

function qrSvg(value) {
  const bytes = new TextEncoder().encode(value);
  const capacities = [17, 32, 53, 78];
  const versionIndex = capacities.findIndex((capacity) => bytes.length <= capacity);
  if (versionIndex < 0) throw new Error("This address is too long for the built-in QR code. Copy the link instead.");
  const version = versionIndex + 1;
  const dataLength = [19, 34, 55, 80][versionIndex];
  const eccLength = [7, 10, 15, 20][versionIndex];
  const size = version * 4 + 17;
  const bits = [];
  const appendBits = (valueBits, count) => {
    for (let bit = count - 1; bit >= 0; bit--) bits.push((valueBits >>> bit) & 1);
  };

  appendBits(0b0100, 4);
  appendBits(bytes.length, 8);
  bytes.forEach((byte) => appendBits(byte, 8));
  const capacityBits = dataLength * 8;
  for (let i = 0; i < Math.min(4, capacityBits - bits.length); i++) bits.push(0);
  while (bits.length % 8) bits.push(0);
  const data = [];
  for (let i = 0; i < bits.length; i += 8) {
    data.push(bits.slice(i, i + 8).reduce((valueBit, bit) => (valueBit << 1) | bit, 0));
  }
  for (let pad = 0; data.length < dataLength; pad++) data.push(pad % 2 ? 0x11 : 0xec);
  const codewords = data.concat(qrErrorCorrection(data, eccLength));

  const matrix = Array.from({ length: size }, () => Array(size).fill(null));
  const setFunction = (x, y, dark) => {
    if (x >= 0 && x < size && y >= 0 && y < size) matrix[y][x] = dark;
  };
  const drawFinder = (left, top) => {
    for (let dy = -1; dy <= 7; dy++) {
      for (let dx = -1; dx <= 7; dx++) {
        const x = left + dx;
        const y = top + dy;
        const inside = dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6;
        const dark = inside && (dx === 0 || dx === 6 || dy === 0 || dy === 6 ||
          (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4));
        setFunction(x, y, dark);
      }
    }
  };
  drawFinder(0, 0);
  drawFinder(size - 7, 0);
  drawFinder(0, size - 7);

  for (let i = 8; i < size - 8; i++) {
    if (matrix[6][i] === null) setFunction(i, 6, i % 2 === 0);
    if (matrix[i][6] === null) setFunction(6, i, i % 2 === 0);
  }
  if (version >= 2) {
    const center = [18, 22, 26][version - 2];
    for (let dy = -2; dy <= 2; dy++) {
      for (let dx = -2; dx <= 2; dx++) {
        setFunction(center + dx, center + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1);
      }
    }
  }
  const formatPositions = [];
  for (let i = 0; i <= 5; i++) formatPositions.push([8, i]);
  formatPositions.push([8, 7], [8, 8], [7, 8]);
  for (let i = 9; i < 15; i++) formatPositions.push([14 - i, 8]);
  for (let i = 0; i < 8; i++) formatPositions.push([size - 1 - i, 8]);
  for (let i = 8; i < 15; i++) formatPositions.push([8, size - 15 + i]);
  formatPositions.forEach(([x, y]) => setFunction(x, y, false));
  setFunction(8, size - 8, true);

  let bitIndex = 0;
  let upward = true;
  for (let right = size - 1; right >= 1; right -= 2) {
    if (right === 6) right--;
    for (let vertical = 0; vertical < size; vertical++) {
      const y = upward ? size - 1 - vertical : vertical;
      for (let offset = 0; offset < 2; offset++) {
        const x = right - offset;
        if (matrix[y][x] !== null) continue;
        const bit = bitIndex < codewords.length * 8
          ? ((codewords[bitIndex >>> 3] >>> (7 - (bitIndex & 7))) & 1)
          : 0;
        matrix[y][x] = Boolean(bit ^ (((x + y) % 2) === 0 ? 1 : 0));
        bitIndex++;
      }
    }
    upward = !upward;
  }

  let format = (0b01 << 3);
  let remainder = format << 10;
  for (let bit = 14; bit >= 10; bit--) {
    if ((remainder >>> bit) & 1) remainder ^= 0x537 << (bit - 10);
  }
  format = ((format << 10) | remainder) ^ 0x5412;
  formatPositions.forEach(([x, y], i) => setFunction(x, y, Boolean((format >>> i) & 1)));
  setFunction(8, size - 8, true);

  const path = [];
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      if (matrix[y][x]) path.push(`M${x + 4},${y + 4}h1v1h-1z`);
    }
  }
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${size + 8} ${size + 8}" role="img" aria-label="QR code for ${escapeText(value)}"><rect width="100%" height="100%" fill="white"/><path d="${path.join("")}" fill="#101827"/></svg>`;
}

function qrErrorCorrection(data, degree) {
  const multiply = (left, right) => {
    let result = 0;
    for (let i = 7; i >= 0; i--) {
      result = (result << 1) ^ ((result >>> 7) * 0x11d);
      result ^= ((right >>> i) & 1) * left;
    }
    return result;
  };
  let divisor = [1];
  let root = 1;
  for (let i = 0; i < degree; i++) {
    const next = Array(divisor.length + 1).fill(0);
    divisor.forEach((coefficient, index) => {
      next[index] ^= coefficient;
      next[index + 1] ^= multiply(coefficient, root);
    });
    divisor = next;
    root = multiply(root, 2);
  }
  const remainder = Array(degree).fill(0);
  data.forEach((byte) => {
    const factor = byte ^ remainder[0];
    remainder.shift();
    remainder.push(0);
    for (let i = 0; i < degree; i++) remainder[i] ^= multiply(divisor[i + 1], factor);
  });
  return remainder;
}

$("#theme-button").addEventListener("click", () => {
  setTheme(document.body.dataset.theme === "dark" ? "light" : "dark");
});
$("#qr-button").addEventListener("click", openQrDialog);
$("#close-qr").addEventListener("click", () => qrDialog.close());
$("#copy-url").addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText($("#qr-url").textContent);
    showToast("App link copied.");
  } catch {
    showToast("Copy is unavailable in this browser. Select the link above.");
  }
});
$("#refresh-button").addEventListener("click", refresh);
document.querySelectorAll('input[name="payment"]').forEach((input) => input.addEventListener("change", updateCardField));
$("#plate-type").addEventListener("change", () => renderPlateInputs($("#plate-type").value));
$("#tree-back").addEventListener("click", () => {
  if (!treePath.length) return;
  treeNode = treePath.pop();
  renderTree();
});

setupForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  const candidate = readSetupValues();
  const error = validateProfile(candidate);
  $("#setup-error").textContent = error;
  if (error) return;
  const submit = setupForm.querySelector('button[type="submit"]');
  submit.disabled = true;
  try {
    if (candidate.vip) {
      const membership = await api("subscribe", { uid: candidate.uid, plate: candidate.plate, pay: candidate.pay, card: candidate.card });
      if (!membership.ok) throw new Error(membership.msg || "Could not activate the VIP subscription.");
      candidate.vip = true;
      vipMonthlyFee = Number(membership.monthly_fee) || vipMonthlyFee;
    } else if (profile?.vip) {
      const membership = await api("cancel-vip", { uid: candidate.uid });
      if (!membership.ok) throw new Error(membership.msg || "Could not cancel the VIP subscription.");
      candidate.vip = false;
    }
    profile = candidate;
    saveProfile();
    showParking();
  } catch (submitError) {
    $("#setup-error").textContent = submitError.message || "Could not save your parking profile.";
  } finally {
    submit.disabled = false;
  }
});

async function initialize() {
  const savedTheme = localStorage.getItem(THEME_KEY);
  setTheme(savedTheme);
  try {
    profile = readProfile();
    if (profile) showParking();
    else showSetup();
    await loadTree();
    const membership = await api("membership", { uid: profile?.uid || "" });
    vipMonthlyFee = Number(membership.monthly_fee);
    if (!Number.isFinite(vipMonthlyFee) || vipMonthlyFee < 0) throw new Error("The parking host returned an invalid VIP subscription price.");
    if (profile) {
      profile.vip = Boolean(membership.active);
      saveProfile();
    }
    updateVipOffer();
  } catch (error) {
    setConnection(false);
    if (profile) showError(error.message || "Could not initialize the parking app.");
    else {
      showSetup();
      $("#setup-error").textContent = error.message || "Could not load vehicle types from the parking host.";
    }
  }
}

initialize();
