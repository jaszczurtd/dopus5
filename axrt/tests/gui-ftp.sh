#!/usr/bin/env bash
# The shipped FTP button bank and the GTK windows it opens.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

ftp_focus() {
    local window
    window=$(gtk_window_named "$1") && focus_gtk_window "$window" &&
        xprop -id "$window" WM_CLASS | grep -q 'dopus-dialog'
}
ftp_key() {
    local title=$1
    shift
    wait_until "$(scaled 12)" ftp_focus "$title" && xd key "$@"
}
frames_value=$(cat "$RUN_DIR/USERSYS/Prefs/Env-Archive/dopus/LinuxFrames" 2>/dev/null || echo 0)
linux_frames 1
trap 'linux_frames "$frames_value"' EXIT

bank=FTP_buttons
bank_title='FTP sites'
book='Opus FTP Sites'
connect='Connect to FTP Site'
picker='Choose an FTP Site'
new_site='New FTP Site'
options='Edit Default FTP Options'
sites=$(realpath -m "$TEST_WORK/../run/DOpus5/System/ftp_sites")
site=0000-gtk-ftp-fixture.invalid

r=1
if dopus_cmd "+LoadButtons DOpus5:Buttons/$bank" &&
    wait_until "$(scaled 10)" gtk_window_named "$bank_title"; then
    panel=$(gtk_window_named "$bank_title")
    eval "$(window_shell "$panel")"
    if xprop -id "$panel" WM_WINDOW_ROLE | grep -q 'dopus-button-bank'; then
        r=0
        xd mousemove --window "$panel" "$((WIDTH / 2))" 25 click 1
    fi
fi
step "the shipped FTP bank uses the GTK button panel" $r "${WIDTH:-?}x${HEIGHT:-?}"

r=1 stage='open the new site form'
if ftp_key "$book" alt+n; then
    stage='enter the host'
    if ftp_key "$new_site" ctrl+a; then
        xd type "$site"
        xd key Return
        stage='save the address book'
        if ftp_key "$book" alt+s; then
            stage='read back the saved site'
            wait_until "$(scaled 10)" grep -aFq "$site" "$sites" && r=0
        fi
    fi
fi
step "the GTK address book saves a new site" $r "(last step: $stage)"
if ((r)); then
    for title in "$new_site" "$book"; do
        if ftp_focus "$title"; then xd key Escape; pause 0.5; fi
    done
fi

close_bank "$bank" "$bank_title"
wide_bank=$TEST_WORK/wide-ftp-buttons
last_button=$TEST_WORK/wide-ftp-last-button
r=1
if load_bank "$wide_bank" "Wide FTP buttons" \
    "Address Book|0|0|FTPAddressBook" \
    "Every FTP toolbar label is visible at its natural width|0|1|touch '$last_button'"; then
    panel=$(gtk_window_named "Wide FTP buttons")
    eval "$(window_shell "$panel")"
    if (( WIDTH > 165 )); then
        xd mousemove --window "$panel" "$((WIDTH - 7))" "$((HEIGHT - 4))" click 1
        wait_until "$(scaled 10)" test -e "$last_button" && r=0
    fi
fi
step "a compact GTK bank grows past its saved width and reaches the last button at the right edge" $r "${WIDTH:-?}x${HEIGHT:-?}"
close_bank "$wide_bank" "Wide FTP buttons"

r=1
if dopus_cmd "+FTPConnect GUI" &&
    ftp_key "$connect" alt+a &&
    ftp_key "$picker" Escape &&
    ftp_key "$connect" Escape; then
    r=0
fi
step "the GTK connect window opens the GTK site picker and accepts cancel" $r

r=1 stage='open the site picker'
if dopus_cmd "+FTPConnect GUI" && ftp_key "$connect" alt+a &&
    wait_until "$(scaled 12)" ftp_focus "$picker"; then
    # The fixture sorts before the shipped entries. Select it in the picker,
    # then remove it through the separately opened main address book.
    picker_window=$(gtk_window_named "$picker")
    xd mousemove --window "$picker_window" 62 56 click 1
    stage='remove the selected site from the main address book'
    if dopus_cmd "+FTPAddressBook" && ftp_key "$book" alt+d && ftp_key "$book" alt+s; then
        stage='read the host retained by the picker'
        if ftp_key "$picker" alt+s && ftp_key "$connect" ctrl+a ctrl+c; then
            [[ $(timeout 3 "$CLIPBOARD_PEER" read) == "$site" ]] && r=0
        fi
    fi
fi
step "an open FTP picker retains its selection across address book edits" $r "(last step: $stage)"
for title in "$book" "$picker" "$connect"; do
    if ftp_focus "$title"; then xd key Escape; pause 0.5; fi
done

r=1
if dopus_cmd "+FTPOptions DEFAULT" &&
    ftp_key "$options" alt+o &&
    ftp_key 'Open DEFAULT FTP Options' Escape &&
    ftp_key "$options" alt+f &&
    ftp_key 'List Format' Escape &&
    ftp_key "$options" Escape; then
    r=0
fi
step "FTP options open the GTK file chooser and GTK lister format editor" $r

r=1
if dopus_cmd "+FTPOptions DEFAULT" &&
    ftp_key "$options" alt+f &&
    wait_until "$(scaled 12)" ftp_focus 'List Format' &&
    dopus_cmd "+FTPQuit FORCE"; then
    format_gone() { ! gtk_window_named 'List Format' > /dev/null; }
    wait_until "$(scaled 12)" format_gone && r=0
fi
step "FTP Quit closes an open options format editor" $r

r=1
if dopus_cmd "+FTPAddressBook" && ftp_key "$book" Escape; then
    r=0
fi
step "the FTP module restarts after FTP Quit" $r

alive
step "Opus remains alive after closing the FTP windows" $?
finish gui-ftp
