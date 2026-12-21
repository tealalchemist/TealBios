// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// Filters the compatibility table by game name. Without scripts the whole
// list still shows; the search box only appears when this runs.
const filter = document.querySelector('.filter');
const input = document.getElementById('compat-filter');
const shown = document.getElementById('compat-shown');
const rows = [...document.querySelectorAll('#compat-rows tr')];
const names = rows.map(row => row.cells[0].textContent.toLocaleLowerCase());

function update() {
  const query = input.value.trim().toLocaleLowerCase();
  let count = 0;

  rows.forEach((row, index) => {
    const match = names[index].includes(query);
    row.hidden = !match;

    if (match) {
      count += 1;
    }
  });

  shown.textContent = query ? `${count} of ${rows.length} games` : '';
}

input.addEventListener('input', update);
filter.hidden = false;
