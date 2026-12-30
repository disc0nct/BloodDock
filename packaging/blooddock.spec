Name:           blooddock
Version:        1.7.2
Release:        1
Summary:        Sleek application dock built in Blood
License:        MIT AND Apache-2.0 AND ISC
URL:            https://github.com/disc0nct/BloodDock
Source0:        %{name}-%{version}.tar.gz
BuildArch:      x86_64
ExclusiveArch:  x86_64
Requires:       glib2

%global debug_package %{nil}
%define __os_install_post %{nil}

%description
BloodDock is a slim application dock for Linux desktops with pinned and
running apps, continuous bell-curve magnification, selectable click effects,
glowing running indicators, BloodHeroUI sidebar Preferences with live preview,
dock styles, and full off-screen auto-hide.

%prep
%autosetup

%build
# Prebuilt release binary is shipped in the binary package tarball.

%install
rm -rf %{buildroot}
install -d %{buildroot}%{_bindir}
install -d %{buildroot}%{_libdir}/blooddock
install -d %{buildroot}%{_datadir}/applications
install -d %{buildroot}%{_datadir}/metainfo
install -d %{buildroot}%{_datadir}/doc/blooddock
install -m 0755 BloodDock %{buildroot}%{_libdir}/blooddock/BloodDock
install -m 0644 libwgpu_native.so %{buildroot}%{_libdir}/blooddock/libwgpu_native.so
install -m 0755 blooddock-wrapper.sh %{buildroot}%{_bindir}/BloodDock
install -m 0644 blooddock.desktop %{buildroot}%{_datadir}/applications/blooddock.desktop
install -m 0644 blooddock.metainfo.xml %{buildroot}%{_datadir}/metainfo/blooddock.metainfo.xml
install -m 0644 LICENSE BLOODHEROUI-LICENSE.txt BLOODHEROUI-NOTICE.txt README.md CHANGELOG.md %{buildroot}%{_datadir}/doc/blooddock/
install -d %{buildroot}%{_datadir}/doc/blooddock/docs
install -m 0644 docs/*.md %{buildroot}%{_datadir}/doc/blooddock/docs/
for size in 16 24 32 48 64 128 256 512; do
  install -D -m 0644 "assets/icon/blooddock-${size}.png" "%{buildroot}%{_datadir}/icons/hicolor/${size}x${size}/apps/blooddock.png"
done

%files
%{_bindir}/BloodDock
%{_libdir}/blooddock/BloodDock
%{_libdir}/blooddock/libwgpu_native.so
%{_datadir}/applications/blooddock.desktop
%{_datadir}/metainfo/blooddock.metainfo.xml
%{_datadir}/icons/hicolor/*/apps/blooddock.png
%license %{_datadir}/doc/blooddock/LICENSE
%license %{_datadir}/doc/blooddock/BLOODHEROUI-LICENSE.txt
%license %{_datadir}/doc/blooddock/BLOODHEROUI-NOTICE.txt
%doc %{_datadir}/doc/blooddock/README.md
%doc %{_datadir}/doc/blooddock/CHANGELOG.md
%doc %{_datadir}/doc/blooddock/docs/*

%post
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q %{_datadir}/applications || :
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t %{_datadir}/icons/hicolor || :
fi

%postun
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q %{_datadir}/applications || :
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t %{_datadir}/icons/hicolor || :
fi

%changelog
* Wed Dec 30 2026 disc0nct <disc0nect@users.noreply.github.com> - 1.7.2-1
- Build Linux release packages on Ubuntu 24.04 with BLOOD_CPU=generic so they require at most glibc 2.39 and run on CPUs without AVX2/BMI2.

* Mon Dec 28 2026 disc0nct <disc0nect@users.noreply.github.com> - 1.7.1-1
- Fix What's New null/absent release notes parsing, heading preservation, and emphasis cleanup; route scrollbar input through overlay-aware scroll picking and skip non-draggable tiny tracks; report wget Content-Length progress and Windows preparing state; keep warm-frame scrollbar buffers preallocated.

* Mon Dec 28 2026 disc0nct <disc0nect@users.noreply.github.com> - 1.7.0-1
- Add a themed draggable Settings scrollbar, animated download/verify/install update progress, an explicit Relaunch BloodDock action after verified installs, and a What's New card from GitHub release notes.

* Mon Dec 28 2026 disc0nct <disc0nect@users.noreply.github.com> - 1.6.0-1
- Add five selectable dock click effects (Ripple, Glow, Spring, Tactile, Off), rebuild Preferences on BloodHeroUI with a dark BloodRed theme, and move the toolchain to Blood 0.0.25.

* Sat Dec 26 2026 disc0nct <disc0nect@users.noreply.github.com> - 1.5.0-1
- Remove clipped rectangular shadows from the Solid dock and hover preview, add automatic app-icon indicator colors and six indicator shapes (Dots/Pills/Bars/Rings/Squares/Diamond), and center hover preview app names.

* Sat Dec 26 2026 disc0nct <disc0nect@users.noreply.github.com> - 1.4.0-1
- Keep the dock and interactive preview visible while hovering the preview with auto-hide or smart-hide enabled, add minimized-window preview frames, add seven dock customization settings, and redesign Preferences with a sidebar, live dock preview and new Previews tab.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.9-1
- Embed the BloodDock brand icon in the Windows executable and UI host window class, and verify it in the Windows smoke test.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.8-1
- Add Linux and Windows smoke-test coverage for intelligent auto-hide hide/reveal timing; package with the 1.3.7 runtime fix.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.7-1
- Refresh intelligent auto-hide overlap state on the 60 ms watch tick with event-invalidated native caching on Linux and Windows, and skip non-intersecting windows in the Windows overlap scan.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.6-1
- Optimize CPU and memory use: idle/multi-window wait scheduling, one-tile 20 fps preview refresh at display resolution, lazy preview window lifecycle with renderer release, compact GPU/font caches, cached Windows window keys, direct Linux XImage sampling, and a Windows hover-leave fix.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.5-1
- Add Preferences About tab with app/platform/license/project details and move the GitHub Release updater there from Behavior.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.4-1
- Show all windows of an app in an interactive hover-preview grid with click-to-focus and click-away dismissal, attention badges, pinned-app search, app open/close animations, real glass/styled docks, and off-screen startup placement without a top-left flash.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.3-1
- Resolve running-app icons from actual windows/processes and UWP packages, and render smooth DirectComposition rounded dock borders.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.2-1
- Sync Linux and Windows code paths: WGPU image reuse, overlap workspace filtering, Windows live smoke, and stricter parity checks.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.1-1
- Add Linux/Windows parity guard, synchronized version metadata checks, and CI parity steps on both runners.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.3.0-1
- Add Windows updater, UWP app discovery, virtual-desktop filtering, drag reorder, SVG fallback, preview buffer/texture reuse, installer uninstall support, and Linux Xvfb smoke tests.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.2.1-1
- Windows: start without a console window, remove the dark Mica fill around rounded dock corners, and preview only running/open apps.

* Fri Dec 25 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.2.0-1
- Add hover window previews (non-activating live thumbnail card with app name and window title).

* Thu Dec 24 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.1.0-1
- Add right-click Pin for running unpinned apps, persisted to apps.conf.

* Thu Dec 24 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.0.1-1
- Windows preview fixes: right/middle click input, high-resolution icons, Windows Terminal/Notepad icon resolution, and installer reinstall behavior.

* Thu Dec 24 2026 disc0nct <disc0nct@users.noreply.github.com> - 1.0.0-1
- Initial BloodDock release
