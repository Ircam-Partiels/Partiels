-- Sets the layout of the disk image of Partiels (see CPACK_DMG_DS_STORE_SETUP_SCRIPT in CMakeLists.txt): CPack runs the
-- script with the name of the mounted volume, and the Finder writes the .DS_Store file that refers to the background
-- image copied by CPack in the volume
on run argv
    set volumeName to item 1 of argv
    tell application "Finder"
        tell disk volumeName
            open
            set current view of container window to icon view
            set toolbar visible of container window to false
            set statusbar visible of container window to false
            set the bounds of container window to {200, 120, 800, 530}
            set viewOptions to the icon view options of container window
            set arrangement of viewOptions to not arranged
            set icon size of viewOptions to 64
            set background picture of viewOptions to file ".background:background.tiff"
            set position of item "Partiels.app" of container window to {166, 94}
            set position of item "Applications" of container window to {432, 94}
            set position of item "About.txt" of container window to {392, 280}
            set position of item "ChangeLog.txt" of container window to {512, 280}
            delay 2
            close
        end tell
    end tell
    -- Waits for the Finder to write the .DS_Store file before CPack unmounts the volume
    set dsStore to "/Volumes/" & volumeName & "/.DS_Store"
    repeat 20 times
        if (do shell script "test -f " & quoted form of dsStore & " && echo yes || echo no") is "yes" then exit repeat
        delay 1
    end repeat
end run
