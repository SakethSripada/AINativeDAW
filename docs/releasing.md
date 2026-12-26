# Releasing

A tag builds the disk image for Macs, the installer for Windows and the package for Linux, and puts them into a draft of a
release. Nothing is public until the draft is published.

## Once: signing for the Mac

Without this the program works, but a Mac refuses to open it until its owner allows it in System Settings.

1. Join the [Apple Developer Program](https://developer.apple.com/programs/).
2. Make a **Developer ID Application** certificate. In Xcode: Settings, Accounts, Manage Certificates, the plus button.
3. In Keychain Access, find it under My Certificates, and export it as a `.p12` file with a password.
4. Make an app-specific password at [account.apple.com](https://account.apple.com), under Sign-In and Security.
5. In the repository's settings, under Secrets and variables, Actions, add:

| Secret | Value |
|---|---|
| `MAC_CERTIFICATE` | the `.p12` file as text: `base64 -i certificate.p12 \| pbcopy` puts it on the clipboard |
| `MAC_CERTIFICATE_PASSWORD` | the password of the `.p12` file |
| `APPLE_ID` | the email address of the Apple account |
| `APPLE_TEAM` | the team ID, ten characters, on the membership page of the developer account |
| `APPLE_PASSWORD` | the app-specific password |

The certificate and the passwords belong nowhere else, and never into a commit.

## Every time

1. Set the version in `CMakeLists.txt`, in the line that begins with `project(SpritzDAW`.
2. Run the Release workflow by hand and try what it builds, on each system.
3. Tag the commit with the same version and push the tag:

```bash
git tag v0.1.0
git push origin v0.1.0
```

4. Look through the draft under Releases, write what is new, and publish it.
