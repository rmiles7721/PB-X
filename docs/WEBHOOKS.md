# Posts to Discord, Slack and other services

PB-X can write in a Discord or Slack channel when something happens on the
board.  Those services call this a web hook: a secret address, and what is sent
there appears in the channel.

    Night Owl logged on
    Night Owl wrote "New tosser" in General
    Night Owl uploaded TOSSER.ZIP to Utilities: A mail tosser

## Set it up

1. Get the address.
   * **Discord**: the channel's settings, Integrations, Webhooks, New Webhook, Copy Webhook URL.
   * **Slack**: make an app at api.slack.com/apps, switch on Incoming Webhooks, Add New Webhook to Workspace.
2. **pbxcfg, PB-X Settings, Networks, Posts to Discord, Slack**: pick one of the
   five, paste the address, switch it on and choose what is posted.
3. pbxd must be running.  Its log says "Web hook 1: works" after the first post.
   A change counts at once, without a restart.

Keep the address secret: anybody who has it can write in your channel.  PB-X never
puts it in a log.

| In PBX.INI, `[Webhook 1]` to `[Webhook 5]` | Default | |
|---|---|---|
| `Enabled` | No | |
| `Name` | | for the log |
| `Url` | | the address |
| `Format` | Auto | `Discord`, `Slack` or `JSON`.  Auto goes by the address |
| `Logon`, `Logoff` | Yes, No | |
| `Post` | Yes | new messages |
| `Upload` | Yes | new files |
| `AreaLevel` | | messages and files of areas up to this level.  Empty = what a new user may read |
| `Badge` | Yes | [badges](BADGES.md) earned |
| `NewUser` | No | |
| `Page` | No | somebody pages the sysop (not why) |

## What is never sent

* Real names.  A caller without a handle is "A caller".
* Private messages, internet email and netmail.
* Messages and files in areas above `AreaLevel`, or that need a flag.
* The text of a message: only its subject.
* Callers who logged on invisibly: not their logon, logoff, badges or pages.
* Uploads that wait for approval.  They are posted when you approve them.

Callers can't use bold text, links or `@everyone` to disturb the channel.

Messages from other boards aren't posted, and neither are those that come in with a
QWK packet over FTP.

## Your own words

    [Webhook Texts]
    Logon = {who} is on the board
    Post = New in {area}: "{subject}" by {who}

| | Words in it |
|---|---|
| `Logon` `Logoff` `Page` | `{who}` `{node}` |
| `Post` | `{who}` `{subject}` `{area}` |
| `Upload` | `{who}` `{file}` `{area}` `{about}` |
| `Badge` | `{who}` `{badge}` `{about}` |
| `NewUser` | `{who}` |

## Other services

With `Format = JSON` each event is one POST, for Home Assistant, Node-RED or a
program of yours.  Then the address may also be `http://` in your own network.

    {"text":"Night Owl logged on","kind":"Logon","node":"1","time":"1798740000","who":"Night Owl"}

## When it doesn't work

* "refused (answer 404)" or 401, 403: the address is wrong, or the web hook was
  deleted there.
* "no answer": PB-X tries again six times, for about half an hour, and then gives up.
* The programs put events in `DATA\HOOKS`; pbxd takes them out within a second or
  two.  What is older than an hour (pbxd was off) isn't sent.
