cask "hxlings" do
  version "0.2.0"
  sha256 "43dcf3de0fc60c8535e4318bcba20d48b3a6134da4cb6dc13a2c36189c095148"

  url "https://github.com/FarnaHerry/Hxlings/releases/download/v#{version}/hxlings-#{version}-macos-arm64.dmg"
  name "Hxlings"
  desc "Desktop GUI manager for xlings built with mcpp and HuxerUI"
  homepage "https://github.com/FarnaHerry/Hxlings"

  depends_on arch: :arm64

  app "Hxlings.app"

  zap trash: [
    "~/Library/Application Support/hxlings",
    "~/Library/Preferences/io.github.farnaherry.hxlings.plist",
  ]

  caveats <<~EOS
    Hxlings is currently ad-hoc signed (not notarized with an Apple Developer ID).
    Before first launch (or if macOS Gatekeeper blocks opening Hxlings), clear the
    quarantine attribute manually:

      xattr -dr com.apple.quarantine /Applications/Hxlings.app
  EOS
end
