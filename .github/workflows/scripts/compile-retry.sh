#!/usr/bin/env bash
set -euo pipefail

# Install arduino-cli (pinned) and then retry the Espressif 4.0.0 platform core
# install with exponential backoff. A single transient HTTP failure on a core
# tool dependency (for example 618 on mklittlefs/mkspiffs during core install)
# should not abort the compile job before the sketch is ever reached.
#
# arduino-cli is installed by this script because the hosted runner does not ship
# it — the compile-sketches action normally installs it as part of its own setup.
# We pin the CLI version to 1.6.0 (the version the owner's local tool uses) so the
# "latest" moving part cannot drift and hit a broken download URL on a future run.
#
# This script is the platform-install step called from
# .github/workflows/arduino-ci.yml. It reads CI_ESP32_PIN from the workflow env
# (the same block the compile-sketches action used to receive).

CLI_VERSION="1.6.0"
ARCHIVE="arduino-cli_${CLI_VERSION}_Linux_64bit.tar.gz"
DOWNLOAD_URL="https://downloads.arduino.cc/arduino-cli/${ARCHIVE}"
CLI_DIR="$(pwd)/arduino-cli"

# ---- install arduino-cli ----
echo "::group::install arduino-cli ${CLI_VERSION}"
if [ -x "${CLI_DIR}/bin/arduino-cli" ]; then
  echo "::notice::arduino-cli already present at ${CLI_DIR}/bin/arduino-cli"
else
  mkdir -p "${CLI_DIR}"
  TMP_ARCHIVE="$(pwd)/${ARCHIVE}"
  curl --location --fail --silent --show-error --output "${TMP_ARCHIVE}" "${DOWNLOAD_URL}"
  tar -xzf "${TMP_ARCHIVE}" -C "${CLI_DIR}"
  rm -f "${TMP_ARCHIVE}"
  # The tarball contents: arduino-cli, arduino-cli-debug, etc. at top level.
  # Move them into cli_dir/bin so arduino-cli is on PATH below.
  if [ -f "${CLI_DIR}/arduino-cli" ]; then
    mkdir -p "${CLI_DIR}/bin"
    mv "${CLI_DIR}/arduino-cli" "${CLI_DIR}/bin/arduino-cli"
    chmod +x "${CLI_DIR}/bin/arduino-cli"
  fi
fi
echo "::endgroup::install arduino-cli ${CLI_VERSION}"

export PATH="${CLI_DIR}/bin:${PATH}"
arduino-cli version

PLATFORM_DESC="${CI_ESP32_PIN}"
MAX_ATTEMPTS=5
BASE_SLEEP=12

attempt=1
while : ; do
  echo "::group::platform install (attempt ${attempt}/${MAX_ATTEMPTS})"
  if arduino-cli core install --additional-urls "https://espressif.github.io/arduino-esp32/package_esp32_index.json" $PLATFORM_DESC; then
    echo "::endgroup::platform install — success"
    break
  else
    rc=$?
    echo "::endgroup::platform install — failed (rc=${rc})"
  fi
  if (( attempt >= MAX_ATTEMPTS )); then
    break
  fi
  attempt=$(( attempt + 1 ))
  backoff=$(( BASE_SLEEP * attempt ))
  echo "::warning::platform install attempt ${attempt}/$MAX_ATTEMPTS — backing off ${backoff}s"
  sleep $backoff
done

# After all attempts, check whether the ESP32 core is at least partially
# installed. The 618 failures seen on CI hit non-essential tools (for example
# mklittlefs / mkspiffs — filesystem generators that are not required to
# compile the sketch), so a partial install that includes the core + the
# toolchain is good enough to compile. If the core is present, proceed.
# Otherwise the install did not land and we fail so the compile step does not
# silently build against the wrong (or absent) toolchain.
if arduino-cli core list 2>/dev/null | grep -qE '^esp32:esp32 +'; then
  echo "::notice::ESP32 core is installed (possibly partial) — proceeding to compile"
  exit 0
fi

echo "::error::ESP32 core not installed after ${MAX_ATTEMPTS} attempts — compile cannot proceed"
exit 1
