// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// Filters the compatibility table by game name and status. Without scripts
// the whole list still shows: the search box only appears, and the status
// counts only become buttons, when this runs.
const filter = document.querySelector('.filter');
const input = document.getElementById('compat-filter');
const shown = document.getElementById('compat-shown');
const rows = [...document.querySelectorAll('#compat-rows tr')];
const names = rows.map(row => row.cells[0].textContent.toLocaleLowerCase());
const buttons = [];
let status = '';

function update() {
  const query = input.value.trim().toLocaleLowerCase();
  let count = 0;

  rows.forEach((row, index) => {
    const nameMatches = names[index].includes(query);
    const statusMatches = !status || row.dataset.status === status;
    const match = nameMatches && statusMatches;
    row.hidden = !match;

    if (match) {
      count += 1;
    }
  });

  buttons.forEach(button => {
    button.setAttribute('aria-pressed', String(button.dataset.status === status));
  });

  const filtered = query || status;
  // The page gives the wording, such as "{count} of {total} games".
  const text = shown.dataset.format.replace('{count}', count).replace('{total}', rows.length);
  shown.textContent = filtered ? text : '';
}

// Choosing the status already chosen shows every status again.
function choose(chosen) {
  if (status === chosen) {
    status = '';
  } else {
    status = chosen;
  }

  update();
}

document.querySelectorAll('.summary li').forEach(item => {
  const button = document.createElement('button');
  button.type = 'button';
  button.dataset.status = item.dataset.status;
  button.setAttribute('aria-pressed', 'false');
  button.append(...item.childNodes);
  button.addEventListener('click', () => choose(button.dataset.status));
  item.append(button);
  buttons.push(button);
});

input.addEventListener('input', update);
filter.hidden = false;
