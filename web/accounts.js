"use strict";
let viewer;
function element(tag, text) {
  const el = document.createElement(tag);
  if (text) el.textContent = text;
  return el;
}
function action(label, fn) {
  const button = element("button", label);
  button.type = "button";
  button.onclick = fn;
  return button;
}
function sheet(dialog, title, locked = false) {
  dialog.replaceChildren();
  dialog.onclose = () => {
    if (!dialog.open) dialog.replaceChildren();
  };
  const heading = element("h2", title);
  heading.id = dialog.id === "gate" ? "accountTitle" : "matchTitle";
  if (locked) dialog.append(element("div", "dim"));
  else {
    const close = action("×", () => dialog.close());
    close.className = "circle dismiss";
    close.ariaLabel = "Close";
    dialog.append(close);
  }
  dialog.oncancel = locked ? (e) => e.preventDefault() : null;
  dialog.append(heading);
  const message = element("p");
  message.role = "status";
  dialog.append(message);
  return message;
}
function input(label, autocomplete = "off", value = "") {
  const field = element("label", label);
  const control = element("input");
  control.required = true;
  control.autocomplete = autocomplete;
  control.value = value;
  if (autocomplete.includes("password") || autocomplete === "one-time-code") control.type = "password";
  if (autocomplete === "new-password") control.minLength = 12;
  if (autocomplete === "username") control.maxLength = 32;
  field.append(control);
  return field;
}
function form(dialog, label, fields, submit) {
  const form = element("form"),
    button = element("button", label);
  form.method = "post";
  button.className = "play";
  form.append(...fields, button);
  form.onsubmit = async (event) => {
    event.preventDefault();
    button.disabled = true;
    try {
      await submit(...fields.map((f) => f.lastElementChild.value));
    } catch (e) {
      statusMessage(dialog, e.message);
    } finally {
      button.disabled = false;
    }
  };
  dialog.append(form);
}
function statusMessage(dialog, text) {
  const message = dialog.querySelector('[role="status"]');
  message.textContent = text;
  message.scrollIntoView({ block: "nearest" });
}
async function change(path, ...values) {
  const r = await fetch("/api/" + path, {
    method: "POST",
    headers: { "X-Dim": "1" },
    body: values.join("\n"),
  });
  if (!r.ok)
    throw Error(
      {
        400: "Check your username and password length.",
        401: "Check your username and password.",
        403: "Check your credentials and permissions.",
        409: "This username is already taken.",
        429: "Too many attempts. Try again in a minute.",
        502: "Metadata service unavailable. Try again later.",
      }[r.status] || "Unable to complete request.",
    );
  return r;
}
function signIn(setup) {
  const gate = $("#gate");
  sheet(gate, setup ? "Create your administrator" : "Welcome back", !viewer.guests);
  const fields = [
    input("Username", "username"),
    input(
      setup ? "Password · 12 or more characters" : "Password",
      setup ? "new-password" : "current-password",
    ),
  ];
  if (setup) {
    gate.append(
      element(
        "p",
        "Use the one-time code from state/setup-code on the server. Choose a username with letters, numbers, dots, dashes or underscores.",
      ),
    );
    fields.push(input("Setup code", "one-time-code"));
  }
  form(gate, setup ? "Create account" : "Sign in", fields, async (name, password, code) => {
    await change(setup ? "setup" : "login", name, password, ...(setup ? [code.trim()] : []));
    location.reload();
  });
  const link = element("a", "Behind Dim");
  link.href = "/report.html";
  gate.append(link);
  gate.showModal();
}
async function account() {
  const gate = $("#gate");
  sheet(gate, viewer.user);
  gate.append(
    element("p", (viewer.admin ? "Administrator" : "Viewer") + " · " + viewer.encoder + " encoding"),
  );
  const fresh = () => input("New password · 12 or more characters", "new-password");
  form(
    gate,
    "Change password",
    [input("Current password", "current-password"), fresh()],
    async (old, pass) => {
      await change("password", viewer.user, old, pass);
      gate.close();
      toast("Password changed. Other sessions signed out.");
    },
  );
  if (!gate.open) gate.showModal();
  if (!viewer.admin) return;
  gate.append(element("h3", "Viewers"));
  const list = element("div");
  gate.append(list);
  const name = input("Username", "username"),
    password = fresh();
  form(gate, "Add viewer", [name, password], async (n, p) => {
    const reset = !!name.lastElementChild.readOnly;
    await change(reset ? "reset" : "users", n, p);
    await account();
    statusMessage(gate, reset ? "Password reset." : "Viewer added.");
  });
  try {
    const users = await (await request("users")).json();
    for (const u of users.filter((u) => !u.admin)) {
      const row = element("div");
      row.append(
        element("strong", u.name),
        action("Reset password", () => {
          name.lastElementChild.value = u.name;
          name.lastElementChild.readOnly = true;
          password.lastElementChild.focus();
          name.parentElement.lastElementChild.textContent = "Reset password";
        }),
        action(u.enabled ? "Disable" : "Enable", async () => {
          try {
            await change("toggle", u.name);
            await account();
          } catch (e) {
            statusMessage(gate, e.message);
          }
        }),
      );
      list.append(row);
    }
  } catch (e) {
    statusMessage(gate, e.message);
  }
}
function matchMovie({ find, match }) {
  const box = $("#matcher");
  sheet(box, "Find metadata");
  box.append(
    element(
      "p",
      "Search sends this title to Cinemeta. A match updates the library for everyone and leaves your files unchanged.",
    ),
  );
  const results = element("section");
  async function apply(id) {
    statusMessage(box, "Updating…");
    try {
      await change("match/" + find, id);
      box.close();
      app.act(13, 0);
      await refresh();
    } catch (e) {
      statusMessage(box, e.message);
    }
  }
  form(box, "Search", [input("Movie or series", "off", $("#panel h2").textContent)], async (query) => {
    results.replaceChildren();
    statusMessage(box, "Searching…");
    const matches = await (await change("find/" + find, query)).json();
    statusMessage(box, matches.length ? "Choose a match" : "No matches found");
    for (const m of matches)
      results.append(action(m.title + " · " + (m.year || m.id), () => apply(m.id)));
  });
  if (match) box.append(action("Remove match · " + match, () => apply("clear")));
  box.append(results);
  box.showModal();
}
document.addEventListener("click", async (e) => {
  const b = e.target.closest("button");
  if (b?.hasAttribute("data-login")) signIn(false);
  if (b?.id === "manage") account();
  if (b?.id === "logout") {
    try {
      await change("logout");
      location.reload();
    } catch (e) {
      toast(e.message);
    }
  }
  if (b?.dataset.find) matchMovie(b.dataset);
});
async function authenticate() {
  viewer = await (await request("session")).json();
  if (!viewer.user && !viewer.guests) return signIn(viewer.setup);
  app.role(viewer.admin, viewer.user ? 1 : 0);
  $(".tools [data-login]").hidden = !!viewer.user;
  $(".profile").hidden = $('nav [data-a="3"]').hidden = !viewer.user;
  if (viewer.user) $(".profile span").textContent = viewer.user[0].toUpperCase();
  await refresh();
  async function check() {
    try {
      const next = await (await request("session")).json();
      if (next.user !== viewer.user || next.guests !== viewer.guests) return location.reload();
      if (!refreshing && !document.querySelector("dialog[open]") && next.revision !== viewer.revision) {
        viewer = next;
        await refresh();
      }
    } catch {
      $("#offline").hidden = false;
    }
    setTimeout(check, 6000);
  }
  setTimeout(check, 6000);
}
window.addEventListener("pageshow", (e) => {
  if (e.persisted) location.reload();
});
