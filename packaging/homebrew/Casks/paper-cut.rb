cask "paper-cut" do
  version "0.7.2"
  sha256 "1c90cb8577c43213fb1927a28b187bfb577d7de1769b3128e204ab63cb8cc7a0"

  url "https://github.com/LLCOOLT/paper-cut/releases/download/v#{version}/papercut-#{version}-macos-universal.zip"
  name "Paper Cut"
  desc "Native port of Paper Mario: The Thousand-Year Door, played from your own disc"
  homepage "https://github.com/LLCOOLT/paper-cut"

  livecheck do
    url :url
    strategy :github_latest
  end

  auto_updates true
  depends_on macos: ">= :monterey"

  app "papercut-#{version}-macos-universal/Paper Cut.app"

  caveats <<~EOS
    Paper Cut needs your own disc image of the GameCube game: nothing from the game comes with it.
    The first start of a release that isn't notarized needs Open Anyway, once,
    in System Settings > Privacy & Security.
  EOS
end
