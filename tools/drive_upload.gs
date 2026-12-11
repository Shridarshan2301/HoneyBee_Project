/**
 * HiveSense – Google Drive + Google Sheets receiver (Google Apps Script)
 *
 * Deploy: Deploy → New deployment → Web app
 *         Execute as: Me   ·   Who has access: Anyone
 * Then put the /exec URL in CONFIG_HS_DRIVE_URL and the TOKEN below in
 * CONFIG_HS_DRIVE_TOKEN. "Anyone" only means the node can call the URL
 * without a Google sign-in: requests without the right token are rejected,
 * and files are written to YOUR Drive.
 *
 * What it does with each upload:
 *   csv / log → appended to  HiveSense/<device>/csv/<name>  in Drive
 *               (the header line is skipped when the file already exists)
 *               and the rows are appended to the tab <device>-<name> of the
 *               "HiveSense Data" spreadsheet → instant charts / dashboard
 *   audio     → saved as      HiveSense/<device>/audio/<name>
 *
 * After editing, use Deploy → Manage deployments → Edit → New version,
 * so the URL stays the same.
 */

const TOKEN = 'CHANGE-ME-to-a-long-random-string';
const ROOT_FOLDER = 'HiveSense';
const SHEET_NAME = 'HiveSense Data';

function doGet() {
  return json_({ ok: true, service: 'HiveSense receiver' });
}

function doPost(e) {
  try {
    const req = JSON.parse(e.postData.contents);
    if (req.token !== TOKEN) return json_({ ok: false, error: 'unauthorised' });

    const device = safe_(req.device || 'unknown');
    const name = safe_(req.name || 'upload.bin');
    const kind = req.kind === 'audio' ? 'audio' : 'csv';
    const bytes = Utilities.base64Decode(req.data || '');
    const folder = folder_([ROOT_FOLDER, device, kind]);

    if (kind === 'audio') {
      const existing = folder.getFilesByName(name);
      if (!existing.hasNext()) {
        folder.createFile(Utilities.newBlob(bytes, 'audio/wav', name));
      }
      return json_({ ok: true, stored: name, bytes: bytes.length });
    }

    const text = Utilities.newBlob(bytes).getDataAsString();
    const rows = appendText_(folder, name, text);
    appendSheet_(device + '-' + name.replace(/\.[^.]+$/, ''), text);
    return json_({ ok: true, stored: name, rows: rows });
  } catch (err) {
    return json_({ ok: false, error: String(err) });
  }
}

/* Appends CSV text to a Drive file, dropping the header if the file exists. */
function appendText_(folder, name, text) {
  const lines = text.split(/\r?\n/).filter(function (l) { return l.length > 0; });
  const files = folder.getFilesByName(name);
  if (files.hasNext()) {
    const file = files.next();
    const body = lines.slice(1).join('\n');
    if (body) file.setContent(file.getBlob().getDataAsString() + body + '\n');
    return lines.length - 1;
  }
  folder.createFile(name, lines.join('\n') + '\n', MimeType.CSV);
  return lines.length - 1;
}

/* Appends CSV rows to a spreadsheet tab (created with the header row). */
function appendSheet_(tab, text) {
  const rows = Utilities.parseCsv(text).filter(function (r) { return r.join('') !== ''; });
  if (rows.length < 2) return;

  const props = PropertiesService.getScriptProperties();
  let id = props.getProperty('SHEET_ID');
  let ss = null;
  if (id) { try { ss = SpreadsheetApp.openById(id); } catch (e) { ss = null; } }
  if (!ss) {
    ss = SpreadsheetApp.create(SHEET_NAME);
    props.setProperty('SHEET_ID', ss.getId());
  }

  let sh = ss.getSheetByName(tab);
  if (!sh) {
    sh = ss.insertSheet(tab);
    sh.appendRow(rows[0]);
    sh.setFrozenRows(1);
  }
  const data = rows.slice(1).map(function (r) {
    return r.map(function (v) { const n = Number(v); return v !== '' && !isNaN(n) ? n : v; });
  });
  const width = rows[0].length;
  const fixed = data.map(function (r) {
    while (r.length < width) r.push('');
    return r.slice(0, width);
  });
  sh.getRange(sh.getLastRow() + 1, 1, fixed.length, width).setValues(fixed);
}

function folder_(path) {
  let f = DriveApp.getRootFolder();
  path.forEach(function (p) {
    const it = f.getFoldersByName(p);
    f = it.hasNext() ? it.next() : f.createFolder(p);
  });
  return f;
}

function safe_(s) {
  return String(s).replace(/[^A-Za-z0-9._-]/g, '_').slice(0, 80);
}

function json_(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj))
    .setMimeType(ContentService.MimeType.JSON);
}
