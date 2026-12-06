import QtQuick 2.0
import calamares.slideshow 1.0

Presentation {
    id: presentation

    function nextSlide() {
        presentation.goToNextSlide();
    }

    Timer {
        id: advanceTimer
        interval: 8000
        running: presentation.activatedInCalamares
        repeat: true
        onTriggered: nextSlide()
    }

    Slide {
        Rectangle {
            anchors.fill: parent
            color: "#f3f6fb"
            Column {
                anchors.centerIn: parent
                spacing: 14
                width: parent.width * 0.8
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: 26
                    font.bold: true
                    color: "#0f172a"
                    text: "Welkom bij Arento OS"
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 14
                    color: "#475569"
                    text: "Een vertrouwde, razendsnelle Windows 11-ervaring op een rotsvaste open-source Linux-basis. 100% gratis, zonder reclame of telemetrie."
                }
            }
        }
    }

    Slide {
        Rectangle {
            anchors.fill: parent
            color: "#f3f6fb"
            Column {
                anchors.centerIn: parent
                spacing: 14
                width: parent.width * 0.8
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: 26
                    font.bold: true
                    color: "#0067c0"
                    text: "Windows-apps & Gaming klaar voor gebruik"
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 14
                    color: "#475569"
                    text: "Dubbelklik op .exe en .msi bestanden via geïsoleerde Wine-prefixes, of gebruik de Arento Game Bar (Win+G) met GameMode, MangoHud en Steam Proton."
                }
            }
        }
    }

    Slide {
        Rectangle {
            anchors.fill: parent
            color: "#f3f6fb"
            Column {
                anchors.centerIn: parent
                spacing: 14
                width: parent.width * 0.8
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: 26
                    font.bold: true
                    color: "#0f172a"
                    text: "Nooit meer iets kapot"
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 14
                    color: "#475569"
                    text: "Met Btrfs-snapshots, Timeshift-systeemherstel, Arento Update en UFW-beveiliging blijft jouw pc altijd snel en veilig."
                }
            }
        }
    }
}
