"use strict";

const STORAGE_KEY = "parkside.reservations";
const VIP_SPACES = new Set(["A-01", "A-02", "A-03", "A-04", "A-05", "A-06"]);
const HOURLY_RATES = { standard: 0.5, vip: 2 };
const currencyFormatter = new Intl.NumberFormat(undefined, {
  style: "currency",
  currency: "TND",
  minimumFractionDigits: 3,
  maximumFractionDigits: 3
});
const spaces = Array.from({ length: 12 }, (_, index) => {
  const row = index < 6 ? "A" : "B";
  const number = String((index % 6) + 1).padStart(2, "0");
  return `${row}-${number}`;
});

const form = document.querySelector("#booking-form");
const dateInput = document.querySelector("#lot-date");
const startInput = document.querySelector("#start-time");
const endInput = document.querySelector("#end-time");
const bookingTypeInput = document.querySelector("#booking-type");
const map = document.querySelector("#parking-map");
const selectedSpaceName = document.querySelector("#selected-space-name");
const mapHint = document.querySelector("#map-hint");
const estimatedTotal = document.querySelector("#estimated-total");
const priceDetails = document.querySelector("#price-details");
const errorMessage = document.querySelector("#form-error");
const reservationList = document.querySelector("#reservation-list");
const emptyState = document.querySelector("#empty-state");
const toast = document.querySelector("#toast");

let reservations = readReservations();
let selectedSpace = "";
let toastTimeout;

function localDateString(date = new Date()) {
  const year = date.getFullYear();
  const month = String(date.getMonth() + 1).padStart(2, "0");
  const day = String(date.getDate()).padStart(2, "0");
  return `${year}-${month}-${day}`;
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
      paymentStatus: reservation.paymentStatus === "paid" ? "paid" : "unpaid"
    };
  });
}

function saveReservations() {
  localStorage.setItem(STORAGE_KEY, JSON.stringify(reservations));
}

function bookingOverlaps(space, date, start, end) {
  return reservations.some((reservation) =>
    reservation.space === space &&
    reservation.date === date &&
    start < reservation.endTime &&
    end > reservation.startTime
  );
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

function formatMoney(amount) {
  return currencyFormatter.format(amount);
}

function updatePriceSummary() {
  const bookingType = bookingTypeInput.value;
  const rate = HOURLY_RATES[bookingType];
  const duration = durationInHours(startInput.value, endInput.value);
  estimatedTotal.textContent = formatMoney(duration * rate);
  priceDetails.textContent = `${duration} ${duration === 1 ? "hour" : "hours"} at ${formatMoney(rate)}/hour`;
}

function renderMap() {
  const date = dateInput.value;
  const start = startInput.value;
  const end = endInput.value;
  const bookingType = bookingTypeInput.value;
  if (selectedSpace && (
    bookingOverlaps(selectedSpace, date, start, end) ||
    (VIP_SPACES.has(selectedSpace) && bookingType !== "vip")
  )) {
    selectedSpace = "";
    selectedSpaceName.textContent = "Choose a spot on the map";
    mapHint.textContent = "That space is not available for this booking type and time. Choose another.";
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
    const isVipLocked = isVipSpace && bookingType !== "vip";
    const isSelected = selectedSpace === space;
    const button = document.createElement("button");
    button.type = "button";
    button.className = `parking-space${isVipSpace ? " vip-space" : ""} ${isReserved ? "reserved" : isVipLocked ? "vip-locked" : isSelected ? "selected" : "available"}`;
    button.disabled = Boolean(isReserved || isVipLocked);
    const availability = isReserved ? "reserved" : isVipLocked ? "VIP-only, select VIP booking type to reserve" : isSelected ? "selected" : "available";
    button.setAttribute("aria-label", `${space}, ${availability}`);
    button.setAttribute("aria-pressed", String(isSelected));
    button.innerHTML = '<svg viewBox="0 0 24 24" fill="none" aria-hidden="true"><path d="M7.2 4.5h9.6l2.1 4.3v8.5a1 1 0 0 1-1 1h-1.1v1.2h-2v-1.2H9.2v1.2h-2v-1.2H6.1a1 1 0 0 1-1-1V8.8l2.1-4.3Z" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round"/><path d="M7.3 9h9.4M7.5 14.5h.1m8.8 0h.1" stroke="currentColor" stroke-width="1.5" stroke-linecap="round"/><path d="M6 17.3h12" stroke="currentColor" stroke-width="1.5"/></svg>';
    const name = document.createElement("span");
    name.textContent = space;
    button.append(name);
    button.addEventListener("click", () => {
      selectedSpace = space;
      selectedSpaceName.textContent = space;
      mapHint.textContent = `${space}${isVipSpace ? " VIP space" : ""} selected. Complete the form to reserve it.`;
      clearError();
      renderMap();
    });
    fragment.append(button);
  });

  map.replaceChildren(fragment);
  const availableCount = spaces.filter((space) =>
    !(VIP_SPACES.has(space) && bookingType !== "vip") &&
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
    driverName.textContent = reservation.driverName;
    const color = document.createElement("small");
    color.textContent = reservation.color || "No color listed";
    driver.append(driverName, color);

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
    const paymentToggle = document.createElement("button");
    paymentToggle.type = "button";
    paymentToggle.className = "payment-toggle";
    paymentToggle.textContent = isPaid ? "Mark unpaid" : "Mark paid";
    paymentToggle.setAttribute("aria-label", `${isPaid ? "Mark unpaid" : "Mark paid"} for ${reservation.licensePlate}`);
    paymentToggle.addEventListener("click", () => togglePaymentStatus(reservation.id));
    payment.append(paymentTag, paymentToggle);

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
    const bookingType = document.createElement("td");
    const typeTag = document.createElement("span");
    typeTag.className = `type-tag${reservation.bookingType === "vip" ? " vip" : ""}`;
    typeTag.textContent = reservation.bookingType === "vip" ? "VIP" : "Standard";
    bookingType.append(typeTag);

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

function showError(message) {
  errorMessage.textContent = message;
  errorMessage.classList.add("visible");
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
  saveReservations();
  renderReservations();
  showToast(`Payment marked ${reservation.paymentStatus}.`);
}

form.addEventListener("submit", (event) => {
  event.preventDefault();
  clearError();

  const formData = new FormData(form);
  const startTime = String(formData.get("startTime"));
  const endTime = String(formData.get("endTime"));
  const bookingType = String(formData.get("bookingType"));
  if (endTime <= startTime) {
    showError("Departure time must be later than arrival time.");
    endInput.focus();
    return;
  }
  if (!selectedSpace) {
    showError("Select an available parking space on the map first.");
    map.querySelector(".parking-space.available")?.focus();
    return;
  }
  if (VIP_SPACES.has(selectedSpace) && bookingType !== "vip") {
    showError("VIP spaces can only be reserved with VIP booking type.");
    return;
  }
  if (bookingOverlaps(selectedSpace, dateInput.value, startTime, endTime)) {
    showError("That parking space is no longer available for this time. Please choose another.");
    renderMap();
    return;
  }

  const reservation = {
    id: `${Date.now()}-${Math.random().toString(36).slice(2, 8)}`,
    driverName: String(formData.get("driverName")).trim(),
    licensePlate: `${String(formData.get("licensePlateFirst")).trim()} TUN ${String(formData.get("licensePlateSecond")).trim()}`,
    make: String(formData.get("vehicleMake")).trim(),
    model: String(formData.get("vehicleModel")).trim(),
    color: String(formData.get("vehicleColor")).trim(),
    bookingType,
    date: dateInput.value,
    startTime,
    endTime,
    space: selectedSpace,
    amount: calculateAmount(bookingType, startTime, endTime),
    paymentStatus: "unpaid"
  };

  reservations.push(reservation);
  saveReservations();
  renderMap();
  renderReservations();
  form.reset();
  startInput.value = "09:00";
  endInput.value = "11:00";
  bookingTypeInput.value = "standard";
  dateInput.value = reservation.date;
  selectedSpace = "";
  selectedSpaceName.textContent = "Choose a spot on the map";
  mapHint.textContent = "Select an available space to continue.";
  renderMap();
  updatePriceSummary();
  showToast(`Space ${reservation.space} reserved. ${formatMoney(reservation.amount)} due.`);
});

dateInput.addEventListener("change", () => {
  selectedSpace = "";
  selectedSpaceName.textContent = "Choose a spot on the map";
  mapHint.textContent = "Select an available space to continue.";
  clearError();
  renderMap();
});
[startInput, endInput].forEach((input) => input.addEventListener("change", () => {
  clearError();
  renderMap();
  updatePriceSummary();
}));
bookingTypeInput.addEventListener("change", () => {
  clearError();
  renderMap();
  updatePriceSummary();
});

document.querySelector("#today-label").textContent = new Date().toLocaleDateString(undefined, {
  weekday: "short",
  month: "short",
  day: "numeric"
});
dateInput.value = localDateString();
dateInput.min = localDateString();
updatePriceSummary();
renderMap();
renderReservations();
