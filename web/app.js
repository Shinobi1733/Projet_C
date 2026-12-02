"use strict";

const PROFILE_KEY = "parkside.profile";
const STORAGE_KEY = "parkside.reservations";
const VIP_SPACES = new Set(["A-01", "A-02", "A-03", "A-04", "A-05", "A-06"]);
const HOURLY_RATES = { standard: 0.5, vip: 2 };
const VIP_PRICE = 5;
const currencyFormatter = new Intl.NumberFormat(undefined, {
  style: "currency",
  currency: "TND",
  minimumFractionDigits: 3,
  maximumFractionDigits: 3
});
const vehicleTypeTree = {
  "4W (4-wheeled)": {
    "Light cars": {
      "Electric cars": ["Full EV", "Hybrid"],
      "Fuel cars": ["Gasoline", "Diesel"]
    },
    "Heavy (>6 seats)": {
      "Electric heavy": ["Full EV heavy", "Hybrid heavy"],
      "Fuel heavy": ["Gasoline heavy", "Diesel heavy"]
    }
  },
  "2W (2-wheeled)": {
    Cycles: {
      "Electric cycle (E-Bike)": ["E-Bike", "E-Scooter"],
      "Manual cycle (Bike)": ["Road / City bike", "Mountain bike"]
    },
    Motorcycles: {
      "Electric moto": ["E-Motorcycle", "E-Moped"],
      "Normal fuel moto": ["Gas motorcycle", "Gas scooter"]
    }
  }
};
const vehicleTypeOptions = collectVehicleLeaves(vehicleTypeTree);
const spaces = Array.from({ length: 12 }, (_, index) => {
  const row = index < 6 ? "A" : "B";
  const number = String((index % 6) + 1).padStart(2, "0");
  return `${row}-${number}`;
});

const setupView = document.querySelector("#setup-view");
const homeView = document.querySelector("#home-view");
const stationView = document.querySelector("#station-view");
const appShell = document.querySelector(".app-shell");
const setupForm = document.querySelector("#setup-form");
const setupVehicleType = document.querySelector("#setup-vehicle-type");
const newCarType = document.querySelector("#new-car-type");
const paymentMethodInput = document.querySelector("#payment-method");
const cardReferenceField = document.querySelector("#card-reference-field");
const cardReferenceInput = document.querySelector("#card-reference");
const homeCarSelect = document.querySelector("#home-car-select");
const stationCarSelect = document.querySelector("#station-car-select");
const reservationCarSelect = document.querySelector("#reservation-car-select");
const stationForm = document.querySelector("#station-signin-form");
const stationError = document.querySelector("#station-error");
const addCarDialog = document.querySelector("#car-dialog");
const addCarForm = document.querySelector("#add-car-form");
const addCarError = document.querySelector("#add-car-error");
const form = document.querySelector("#booking-form");
const dateInput = document.querySelector("#lot-date");
const startInput = document.querySelector("#start-time");
const endInput = document.querySelector("#end-time");
const map = document.querySelector("#parking-map");
const selectedSpaceName = document.querySelector("#selected-space-name");
const mapHint = document.querySelector("#map-hint");
const estimatedTotal = document.querySelector("#estimated-total");
const priceDetails = document.querySelector("#price-details");
const errorMessage = document.querySelector("#form-error");
const reservationList = document.querySelector("#reservation-list");
const emptyState = document.querySelector("#empty-state");
const toast = document.querySelector("#toast");

let profile = readProfile();
let reservations = readReservations();
let selectedSpace = "";
let toastTimeout;

function localDateString(date = new Date()) {
  const year = date.getFullYear();
  const month = String(date.getMonth() + 1).padStart(2, "0");
  const day = String(date.getDate()).padStart(2, "0");
  return `${year}-${month}-${day}`;
}

function makeId() {
  return `${Date.now()}-${Math.random().toString(36).slice(2, 9)}`;
}

function readProfile() {
  const saved = localStorage.getItem(PROFILE_KEY);
  if (!saved) return null;

  const parsed = JSON.parse(saved);
  if (!parsed || typeof parsed !== "object" || !Array.isArray(parsed.cars) || parsed.cars.length === 0) {
    throw new Error("Saved profile data is invalid.");
  }
  return {
    ...parsed,
    cars: parsed.cars.map((car) => ({ ...car, id: car.id || makeId() })),
    paymentMethod: parsed.paymentMethod === "card-reference" ? "card-reference" : "cash",
    vipActive: Boolean(parsed.vipActive)
  };
}

function readReservations() {
  const saved = localStorage.getItem(STORAGE_KEY);
  if (!saved) return [];

  const parsed = JSON.parse(saved);
  if (!Array.isArray(parsed)) {
    throw new Error("Saved reservation data is not a list.");
  }
  return parsed.map((reservation) => {
    const bookingType = reservation.bookingType === "vip" ? "vip" : "standard";
    return {
      ...reservation,
      bookingType,
      amount: Number.isFinite(reservation.amount)
        ? reservation.amount
        : calculateAmount(bookingType, reservation.startTime, reservation.endTime),
      paymentStatus: reservation.paymentStatus === "paid" ? "paid" : "unpaid",
      paymentMethod: reservation.paymentMethod || "cash"
    };
  });
}

function saveProfile() {
  localStorage.setItem(PROFILE_KEY, JSON.stringify(profile));
}

function saveReservations() {
  localStorage.setItem(STORAGE_KEY, JSON.stringify(reservations));
}

function isVipActive() {
  if (!profile || !profile.vipActive) return false;
  return !profile.vipExpiresAt || new Date(profile.vipExpiresAt) > new Date();
}

function formatMoney(amount) {
  return currencyFormatter.format(amount);
}

function durationInHours(start, end) {
  if (!start || !end || end <= start) return 0;
  const [startHour, startMinute] = start.split(":").map(Number);
  const [endHour, endMinute] = end.split(":").map(Number);
  return ((endHour * 60 + endMinute) - (startHour * 60 + startMinute)) / 60;
}

function calculateAmount(bookingType, start, end) {
  return durationInHours(start, end) * HOURLY_RATES[bookingType];
}

function collectVehicleLeaves(node, path = [], leaves = []) {
  if (Array.isArray(node)) {
    node.forEach((leaf) => leaves.push({
      value: leaf,
      label: [...path, leaf].join(" / ")
    }));
    return leaves;
  }
  Object.entries(node).forEach(([branch, child]) => collectVehicleLeaves(child, [...path, branch], leaves));
  return leaves;
}

function populateVehicleTypeSelect(select) {
  vehicleTypeOptions.forEach(({ value, label }) => {
    const option = document.createElement("option");
    option.value = value;
    option.textContent = label;
    select.append(option);
  });
}

function formatPlate(first, second) {
  return `${first.trim()} TUN ${second.trim()}`;
}

function createCar(formData) {
  const vehicleType = String(formData.get("vehicleType"));
  return {
    id: makeId(),
    make: String(formData.get("make")).trim(),
    model: String(formData.get("model")).trim(),
    licensePlate: formatPlate(formData.get("plateFirst"), formData.get("plateSecond")),
    vehicleType,
    vehicleTypePath: vehicleTypeOptions.find((option) => option.value === vehicleType)?.label || vehicleType,
    color: String(formData.get("color") || "").trim()
  };
}

function setVipDemoActive() {
  const expires = new Date();
  expires.setFullYear(expires.getFullYear() + 1);
  profile.vipActive = true;
  profile.vipDemo = true;
  profile.vipExpiresAt = expires.toISOString();
}

function showView(view) {
  setupView.hidden = view !== "setup";
  homeView.hidden = view !== "home";
  stationView.hidden = view !== "station";
  appShell.hidden = view !== "reservations";
  if (view === "home") renderHome();
  if (view === "reservations") {
    renderMap();
    renderReservations();
    updatePriceSummary();
  }
}

function fillCarSelect(select, selectedId) {
  const fragment = document.createDocumentFragment();
  profile.cars.forEach((car) => {
    const option = document.createElement("option");
    option.value = car.id;
    option.textContent = `${car.make} ${car.model} · ${car.licensePlate} · ${car.vehicleTypePath || car.vehicleType}`;
    fragment.append(option);
  });
  select.replaceChildren(fragment);
  select.value = profile.cars.some((car) => car.id === selectedId)
    ? selectedId
    : profile.cars[0].id;
}

function syncCarSelects() {
  if (!profile) return;
  const selectedId = profile.selectedCarId || profile.cars[0].id;
  fillCarSelect(homeCarSelect, selectedId);
  fillCarSelect(stationCarSelect, selectedId);
  fillCarSelect(reservationCarSelect, selectedId);
  profile.selectedCarId = homeCarSelect.value;
}

function setSelectedCar(id) {
  if (!profile.cars.some((car) => car.id === id)) return;
  profile.selectedCarId = id;
  saveProfile();
  syncCarSelects();
}

function renderHome() {
  syncCarSelects();
  saveProfile();
  document.querySelector("#home-user-id").textContent = `User ID: ${profile.userId}`;
  document.querySelector("#home-member-badge").textContent = isVipActive() ? "VIP DEMO" : "STANDARD";
  document.querySelector("#home-member-badge").className = `member-badge${isVipActive() ? " vip" : ""}`;
  document.querySelector("#sidebar-user-id").textContent = profile.userId;
  document.querySelector("#sidebar-membership").textContent = isVipActive() ? "VIP demo member" : "Standard member";
  document.querySelector("#reserve-description").textContent = isVipActive()
    ? "VIP members can choose any available space."
    : "Standard spaces only · 0.500 TND per hour.";

  const subscriptionTitle = document.querySelector("#subscription-title");
  const subscriptionDescription = document.querySelector("#subscription-description");
  const subscriptionNote = document.querySelector("#subscription-note");
  const subscriptionButton = document.querySelector("#home-vip-button");
  if (isVipActive()) {
    subscriptionTitle.textContent = "VIP demo active";
    subscriptionDescription.textContent = `Active until ${new Date(profile.vipExpiresAt).toLocaleDateString()} · ${formatMoney(VIP_PRICE)} / year`;
    subscriptionNote.textContent = "Demo membership only. No subscription payment was processed.";
    subscriptionButton.textContent = "VIP demo active";
    subscriptionButton.disabled = true;
  } else {
    subscriptionTitle.textContent = "Parkside VIP";
    subscriptionDescription.textContent = `${formatMoney(VIP_PRICE)} / year · VIP spaces and VIP rate`;
    subscriptionNote.textContent = "Demo activation is immediate; no real payment is taken.";
    subscriptionButton.textContent = "Subscribe · 5 TND/year (demo)";
    subscriptionButton.disabled = false;
  }

  const activeCheckin = profile.activeCheckIn;
  const checkinCard = document.querySelector("#active-checkin-card");
  checkinCard.hidden = !activeCheckin;
  if (activeCheckin) {
    const car = profile.cars.find((item) => item.id === activeCheckin.carId);
    document.querySelector("#active-checkin-label").textContent =
      `${car ? `${car.make} ${car.model} · ${car.licensePlate}` : "Vehicle"} · arrived ${new Date(activeCheckin.at).toLocaleString()}`;
  }

  const now = new Date();
  document.querySelector("#today-label").textContent = now.toLocaleDateString(undefined, {
    weekday: "short",
    month: "short",
    day: "numeric"
  });
}

function activateProfile(vipDemo) {
  const formData = new FormData(setupForm);
  const car = createCar(formData);
  profile = {
    userId: String(formData.get("userId")).trim(),
    cars: [car],
    selectedCarId: car.id,
    paymentMethod: String(formData.get("paymentMethod")),
    cardReference: String(formData.get("cardReference") || "").trim(),
    vipActive: false,
    createdAt: new Date().toISOString(),
    activeCheckIn: null
  };
  if (vipDemo) setVipDemoActive();
  saveProfile();
  showView("home");
  showToast(vipDemo ? "VIP demo active for one year. No payment was taken." : "Profile created.");
}

function updatePaymentReferenceVisibility() {
  const needsReference = paymentMethodInput.value === "card-reference";
  cardReferenceField.hidden = !needsReference;
  cardReferenceInput.required = needsReference;
}

function bookingOverlaps(space, date, start, end) {
  return reservations.some((reservation) =>
    reservation.space === space &&
    reservation.date === date &&
    start < reservation.endTime &&
    end > reservation.startTime
  );
}

function updatePriceSummary() {
  if (!profile) return;
  const type = isVipActive() ? "vip" : "standard";
  const rate = HOURLY_RATES[type];
  const duration = durationInHours(startInput.value, endInput.value);
  estimatedTotal.textContent = formatMoney(duration * rate);
  priceDetails.textContent = `${duration} ${duration === 1 ? "hour" : "hours"} at ${formatMoney(rate)}/hour · ${type === "vip" ? "VIP" : "standard"} rate`;
}

function renderMap() {
  if (!profile) return;
  const date = dateInput.value;
  const start = startInput.value;
  const end = endInput.value;
  const vip = isVipActive();
  if (selectedSpace && (
    bookingOverlaps(selectedSpace, date, start, end) ||
    (VIP_SPACES.has(selectedSpace) && !vip)
  )) {
    selectedSpace = "";
    selectedSpaceName.textContent = "Choose a spot on the map";
    mapHint.textContent = "That space is unavailable for this membership and time. Choose another.";
  }
  const fragment = document.createDocumentFragment();

  spaces.forEach((space, index) => {
    if (index === 0 || index === 6) {
      const rowLabel = document.createElement("div");
      rowLabel.className = "row-label";
      rowLabel.textContent = index === 0 ? "ROW A · VIP SPACES" : "ROW B · STANDARD SPACES";
      fragment.append(rowLabel);
    }

    const isReserved = start && end && end > start && bookingOverlaps(space, date, start, end);
    const isVipSpace = VIP_SPACES.has(space);
    const isVipLocked = isVipSpace && !vip;
    const isSelected = selectedSpace === space;
    const button = document.createElement("button");
    button.type = "button";
    button.className = `parking-space${isVipSpace ? " vip-space" : ""} ${isReserved ? "reserved" : isVipLocked ? "vip-locked" : isSelected ? "selected" : "available"}`;
    button.disabled = Boolean(isReserved || isVipLocked);
    const availability = isReserved ? "reserved" : isVipLocked ? "VIP-only" : isSelected ? "selected" : "available";
    button.setAttribute("aria-label", `${space}, ${availability}`);
    button.setAttribute("aria-pressed", String(isSelected));
    button.innerHTML = '<svg viewBox="0 0 24 24" fill="none" aria-hidden="true"><path d="M7.2 4.5h9.6l2.1 4.3v8.5a1 1 0 0 1-1 1h-1.1v1.2h-2v-1.2H9.2v1.2h-2v-1.2H6.1a1 1 0 0 1-1-1V8.8l2.1-4.3Z" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round"/><path d="M7.3 9h9.4M7.5 14.5h.1m8.8 0h.1" stroke="currentColor" stroke-width="1.5" stroke-linecap="round"/><path d="M6 17.3h12" stroke="currentColor" stroke-width="1.5"/></svg>';
    const name = document.createElement("span");
    name.textContent = space;
    button.append(name);
    button.addEventListener("click", () => {
      selectedSpace = space;
      selectedSpaceName.textContent = space;
      mapHint.textContent = `${space}${isVipSpace ? " VIP space" : ""} selected. Complete the reservation.`;
      clearError();
      renderMap();
    });
    fragment.append(button);
  });

  map.replaceChildren(fragment);
  const availableCount = spaces.filter((space) =>
    !(VIP_SPACES.has(space) && !vip) &&
    !(start && end && end > start && bookingOverlaps(space, date, start, end))
  ).length;
  document.querySelector("#available-now").textContent = String(availableCount);
}

function formatDate(date) {
  return new Date(`${date}T12:00:00`).toLocaleDateString(undefined, {
    month: "short",
    day: "numeric",
    year: "numeric"
  });
}

function statusFor(reservation) {
  const end = new Date(`${reservation.date}T${reservation.endTime}`);
  return end < new Date() ? "Completed" : "Upcoming";
}

function renderReservations() {
  const sorted = [...reservations].sort((a, b) =>
    `${a.date}T${a.startTime}`.localeCompare(`${b.date}T${b.startTime}`)
  );
  reservationList.replaceChildren();
  emptyState.hidden = sorted.length > 0;
  document.querySelector("#reservation-count").textContent =
    `${sorted.length} ${sorted.length === 1 ? "reservation" : "reservations"}`;

  sorted.forEach((reservation) => {
    const row = document.createElement("tr");
    const vehicle = document.createElement("td");
    vehicle.innerHTML = '<div class="vehicle-cell"><span class="vehicle-icon" aria-hidden="true"><svg viewBox="0 0 24 24" fill="none"><path d="m5 11 1.6-4.2A2 2 0 0 1 8.5 5.5h7a2 2 0 0 1 1.9 1.3L19 11l1.5 1.4v5.1h-2v1.2h-2v-1.2h-9v1.2h-2v-1.2h-2v-5.1L5 11Z" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round"/><path d="M5.2 11h13.6M6.5 14.5h.1m10.8 0h.1" stroke="currentColor" stroke-width="1.5" stroke-linecap="round"/></svg></span><span></span></div>';
    const vehicleDetails = vehicle.querySelector(".vehicle-cell > span:last-child");
    const vehicleName = document.createElement("strong");
    vehicleName.textContent = `${reservation.make} ${reservation.model}`;
    const plate = document.createElement("small");
    plate.textContent = reservation.licensePlate;
    vehicleDetails.append(vehicleName, plate);

    const driver = document.createElement("td");
    driver.className = "driver-cell";
    const driverName = document.createElement("strong");
    driverName.textContent = reservation.userId || reservation.driverName || "Local user";
    const vehicleType = document.createElement("small");
    vehicleType.textContent = [
      reservation.vehicleTypePath || reservation.vehicleType || "Vehicle type not recorded",
      reservation.vehicleColor || reservation.color
    ].filter(Boolean).join(" · ");
    driver.append(driverName, vehicleType);

    const bookingType = document.createElement("td");
    const typeTag = document.createElement("span");
    typeTag.className = `type-tag${reservation.bookingType === "vip" ? " vip" : ""}`;
    typeTag.textContent = reservation.bookingType === "vip" ? "VIP" : "Standard";
    bookingType.append(typeTag);

    const space = document.createElement("td");
    const spaceTag = document.createElement("span");
    spaceTag.className = "space-tag";
    spaceTag.textContent = reservation.space;
    space.append(spaceTag);

    const dateTime = document.createElement("td");
    dateTime.textContent = `${formatDate(reservation.date)} · ${reservation.startTime}–${reservation.endTime}`;

    const bookingStatusCell = document.createElement("td");
    const bookingStatusTag = document.createElement("span");
    const bookingStatus = statusFor(reservation);
    bookingStatusTag.className = `status-tag${bookingStatus === "Completed" ? " completed" : ""}`;
    bookingStatusTag.textContent = bookingStatus;
    bookingStatusCell.append(bookingStatusTag);

    const total = document.createElement("td");
    total.textContent = formatMoney(reservation.amount);

    const payment = document.createElement("div");
    payment.className = "payment-cell";
    const paymentTag = document.createElement("span");
    const isPaid = reservation.paymentStatus === "paid";
    paymentTag.className = `payment-tag${isPaid ? " paid" : ""}`;
    paymentTag.textContent = isPaid ? "Paid" : "Unpaid";
    const method = document.createElement("small");
    method.textContent = reservation.paymentMethod === "card-reference" ? "Card reference" : "Cash";
    const paymentToggle = document.createElement("button");
    paymentToggle.type = "button";
    paymentToggle.className = "payment-toggle";
    paymentToggle.textContent = isPaid ? "Mark unpaid" : "Mark paid";
    paymentToggle.setAttribute("aria-label", `${isPaid ? "Mark unpaid" : "Mark paid"} for ${reservation.licensePlate}`);
    paymentToggle.addEventListener("click", () => togglePaymentStatus(reservation.id));
    payment.append(paymentTag, method, paymentToggle);

    const paymentCell = document.createElement("td");
    paymentCell.append(payment);

    const action = document.createElement("td");
    const cancelButton = document.createElement("button");
    cancelButton.type = "button";
    cancelButton.className = "remove-button";
    cancelButton.textContent = "Cancel";
    cancelButton.setAttribute("aria-label", `Cancel reservation for ${reservation.licensePlate}`);
    cancelButton.addEventListener("click", () => cancelReservation(reservation.id));
    action.append(cancelButton);
    row.append(vehicle, driver, bookingType, space, dateTime, bookingStatusCell, total, paymentCell, action);
    reservationList.append(row);
  });

  const todayCount = reservations.filter((reservation) => reservation.date === localDateString()).length;
  document.querySelector("#reserved-today").textContent = String(todayCount);
}

function clearError() {
  errorMessage.textContent = "";
  errorMessage.classList.remove("visible");
}

function showError(element, message) {
  element.textContent = message;
  element.classList.add("visible");
}

function showToast(message) {
  toast.textContent = message;
  toast.classList.add("visible");
  window.clearTimeout(toastTimeout);
  toastTimeout = window.setTimeout(() => toast.classList.remove("visible"), 3000);
}

function cancelReservation(id) {
  reservations = reservations.filter((reservation) => reservation.id !== id);
  saveReservations();
  renderMap();
  renderReservations();
  showToast("Reservation cancelled.");
}

function togglePaymentStatus(id) {
  const reservation = reservations.find((item) => item.id === id);
  if (!reservation) return;
  reservation.paymentStatus = reservation.paymentStatus === "paid" ? "unpaid" : "paid";
  reservation.paymentRecordedAt = reservation.paymentStatus === "paid" ? new Date().toISOString() : "";
  saveReservations();
  renderReservations();
  showToast(`Payment marked ${reservation.paymentStatus}.`);
}

function setupCarForReservation(carId) {
  const car = profile.cars.find((item) => item.id === carId);
  if (!car) return null;
  setSelectedCar(carId);
  return car;
}

function addCarFromForm(event) {
  event.preventDefault();
  addCarError.textContent = "";
  addCarError.classList.remove("visible");
  const car = createCar(new FormData(addCarForm));
  if (profile.cars.some((item) => item.licensePlate.toUpperCase() === car.licensePlate.toUpperCase())) {
    showError(addCarError, "That license plate is already in your garage.");
    return;
  }
  profile.cars.push(car);
  profile.selectedCarId = car.id;
  saveProfile();
  addCarDialog.close();
  addCarForm.reset();
  syncCarSelects();
  renderHome();
  showToast(`${car.make} ${car.model} added.`);
}

function startReservation(event) {
  event.preventDefault();
  clearError();
  const formData = new FormData(form);
  const startTime = String(formData.get("startTime"));
  const endTime = String(formData.get("endTime"));
  const car = setupCarForReservation(String(formData.get("carId")));
  if (endTime <= startTime) {
    showError(errorMessage, "Departure time must be later than arrival time.");
    endInput.focus();
    return;
  }
  if (dateInput.value < localDateString()) {
    showError(errorMessage, "Choose today or a future date.");
    dateInput.focus();
    return;
  }
  if (!car) {
    showError(errorMessage, "Choose a vehicle before reserving.");
    reservationCarSelect.focus();
    return;
  }
  if (!selectedSpace) {
    showError(errorMessage, "Select an available parking space on the map first.");
    map.querySelector(".parking-space.available")?.focus();
    return;
  }
  if (VIP_SPACES.has(selectedSpace) && !isVipActive()) {
    showError(errorMessage, "VIP spaces require an active VIP membership.");
    return;
  }
  if (bookingOverlaps(selectedSpace, dateInput.value, startTime, endTime)) {
    showError(errorMessage, "That space is no longer available for this time. Please choose another.");
    renderMap();
    return;
  }

  const bookingType = isVipActive() ? "vip" : "standard";
  const reservation = {
    id: makeId(),
    userId: profile.userId,
    carId: car.id,
    driverName: profile.userId,
    make: car.make,
    model: car.model,
    licensePlate: car.licensePlate,
    vehicleType: car.vehicleType,
    vehicleTypePath: car.vehicleTypePath,
    vehicleColor: car.color,
    bookingType,
    paymentMethod: profile.paymentMethod,
    date: dateInput.value,
    startTime,
    endTime,
    space: selectedSpace,
    amount: calculateAmount(bookingType, startTime, endTime),
    paymentStatus: "unpaid"
  };
  reservations.push(reservation);
  saveReservations();
  renderReservations();
  selectedSpace = "";
  selectedSpaceName.textContent = "Choose a spot on the map";
  mapHint.textContent = "Select an available space to continue.";
  renderMap();
  showToast(`Space ${reservation.space} reserved. ${formatMoney(reservation.amount)} due.`);
}

function startStationCheckin(event) {
  event.preventDefault();
  stationError.textContent = "";
  stationError.classList.remove("visible");
  const car = profile.cars.find((item) => item.id === stationCarSelect.value);
  if (!car) {
    showError(stationError, "Choose a vehicle to sign in.");
    return;
  }
  if (profile.activeCheckIn) {
    showError(stationError, "You already have an active station sign-in.");
    return;
  }
  profile.selectedCarId = car.id;
  profile.activeCheckIn = { carId: car.id, at: new Date().toISOString() };
  saveProfile();
  stationForm.reset();
  showView("home");
  showToast(`${car.licensePlate} signed in at the station.`);
}

setupForm.addEventListener("submit", (event) => {
  event.preventDefault();
  activateProfile(false);
});
document.querySelector("#setup-vip-button").addEventListener("click", () => {
  if (!setupForm.reportValidity()) return;
  activateProfile(true);
});
paymentMethodInput.addEventListener("change", updatePaymentReferenceVisibility);
document.querySelector("#open-station-button").addEventListener("click", () => {
  syncCarSelects();
  stationError.textContent = "";
  stationError.classList.remove("visible");
  showView("station");
});
document.querySelector("#open-reservations-button").addEventListener("click", () => {
  dateInput.value = localDateString();
  dateInput.min = localDateString();
  selectedSpace = "";
  selectedSpaceName.textContent = "Choose a spot on the map";
  mapHint.textContent = isVipActive()
    ? "VIP members can choose any available space."
    : "Standard members can book Row B. Row A is VIP-only.";
  startInput.value = "09:00";
  endInput.value = "11:00";
  showView("reservations");
});
document.querySelector("#home-vip-button").addEventListener("click", () => {
  if (isVipActive()) return;
  setVipDemoActive();
  saveProfile();
  renderHome();
  showToast(`${formatMoney(VIP_PRICE)} / year demo activated. No payment was taken.`);
});
document.querySelector("#station-back-button").addEventListener("click", () => showView("home"));
document.querySelector("#back-home-button").addEventListener("click", () => showView("home"));
homeCarSelect.addEventListener("change", () => setSelectedCar(homeCarSelect.value));
stationCarSelect.addEventListener("change", () => setSelectedCar(stationCarSelect.value));
reservationCarSelect.addEventListener("change", () => setSelectedCar(reservationCarSelect.value));
document.querySelector("#add-car-button").addEventListener("click", () => {
  addCarError.textContent = "";
  addCarError.classList.remove("visible");
  addCarDialog.showModal();
});
document.querySelector("#close-car-dialog").addEventListener("click", () => addCarDialog.close());
addCarForm.addEventListener("submit", addCarFromForm);
stationForm.addEventListener("submit", startStationCheckin);
document.querySelector("#checkout-button").addEventListener("click", () => {
  profile.activeCheckIn = null;
  saveProfile();
  renderHome();
  showToast("Signed out from the station.");
});
form.addEventListener("submit", startReservation);
dateInput.addEventListener("change", () => {
  selectedSpace = "";
  selectedSpaceName.textContent = "Choose a spot on the map";
  clearError();
  renderMap();
});
[startInput, endInput].forEach((input) => input.addEventListener("change", () => {
  clearError();
  renderMap();
  updatePriceSummary();
}));

populateVehicleTypeSelect(setupVehicleType);
populateVehicleTypeSelect(newCarType);
updatePaymentReferenceVisibility();
dateInput.value = localDateString();
dateInput.min = localDateString();
startInput.value = "09:00";
endInput.value = "11:00";
if (profile) {
  if (!profile.selectedCarId || !profile.cars.some((car) => car.id === profile.selectedCarId)) {
    profile.selectedCarId = profile.cars[0].id;
  }
  showView("home");
} else {
  showView("setup");
}
