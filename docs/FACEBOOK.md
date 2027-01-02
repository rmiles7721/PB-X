# The board's Facebook Page

PB-X can post on a Facebook **Page** of the board, and show the sysop what people answer there:

* **Announcements** it makes by itself: new files, callers' badges, new games, texts of
  yours at set times, and new lines of the board's news. Each has its own switch, and all are off at first.
* **Posts people write on the board.** A caller's post waits until the sysop approves it.
* **Comments and private messages**: the sysop reads and answers them on the board, and can hide a comment.

It works for a Page only. Facebook lets no program post on a person's own profile or, since 2024,
in groups. Logons and logoffs aren't posted here; [Bluesky](BLUESKY.md) has those.

**Everything that goes out is public, for everybody on the internet.** Callers are
named by the handle, never by the real name. With `[Login] AskSocial`
([EMAILVAL.md](EMAILVAL.md#two-flags-verified-and-social-media)) only callers who said yes are named or can write.

## Set it up

Facebook wants an "app" of your own between PB-X and the Page. It is free, takes about
half an hour, and only you ever use it. The names of buttons are as of January 2027; Facebook changes them now and then.

1. **Sign up as a developer.** At <https://developers.facebook.com>, logged in with the account that has full
   control of the Page: Get Started. Facebook checks your phone number or email address.
2. **Make the app.** My Apps, Create App. Any name without "Facebook" in it, such as `My board posts`.
   Use case: under Content management, **Manage everything on your Page**. Business portfolio: none is needed.
3. **Permissions.** In the app: Use cases, Customize. Add those you want; "Ready for testing" is enough.

   | Permission | For |
   |---|---|
   | `pages_show_list` | finding your Page (always) |
   | `pages_manage_posts` | posting (always) |
   | `pages_read_engagement` | seeing what is on the Page, so that nothing is posted twice (always) |
   | `pages_read_user_content` | reading comments |
   | `pages_manage_engagement` | answering and hiding comments |
   | `pages_messaging`, `pages_manage_metadata`, `business_management` | private messages (may need the Messenger use case too) |

4. **Get a token.** At <https://developers.facebook.com/tools/explorer>: choose your app at "Meta App", then
   "Get User Access Token", tick the same permissions, Generate Access Token. Facebook asks which Pages: tick yours.
   Copy the long text at "Access Token". It lasts only an hour or two, so go on at once.
5. **Give it to PB-X.** pbxcfg: PB-X Settings (Shift-F4), Networks, "Facebook: the Page's posts".
   * App ID and App secret: in the app, App settings, Basic (Show).
   * Token: what you copied in step 4.
   * Save, then in the board's folder run **`pbxface setup`**. It changes your short token for the Page's own one, which has
     no end date, keeps that in PBX.INI, takes the App secret out again, and says which permissions it has.

   Never send the secret or a token to anybody. Who has the token can post as your Page.
6. **Publish the app.** In the app: App settings, Basic: fill in Privacy policy URL, and User data deletion if it asks.
   PB-X's web server has a page for both, `https://<your board>/facebook.html`. Read it first; it speaks for you. Then Publish.
   **Until the app is published, nobody but you sees what it posts.** You see the posts, so it looks as if all is well.
7. `pbxface check` says whether it works and posts nothing.
8. In pbxcfg set "Facebook on" to Yes and switch on what you want. `pbxface preview` shows what the
   announcements would be now.
9. Run it every few minutes, in PBX.INI:

        [Schedule]
        Every = 5 C:\PB\pbxface.exe

10. Post something with menu function 105 (below), wait for the next run, and look at the Page **in a private window, logged out**.

### What Facebook has to approve, and what not

Facebook gives an app "Standard Access" without asking. That covers people who have a role in the app, and you have one.

| | Without review |
|---|---|
| posts on your own Page, and reading them | yes |
| reading, answering and hiding comments on it | yes, by Facebook's rules. It may leave out who wrote a comment: PB-X shows "somebody" then |
| private messages of your own Page | Facebook's guide says no review is needed. Others report that only people with a role in the app can be answered. Try it; `pbxface status` and menu function 105 say when Facebook refuses |
| Pages of other people | no: App Review and a verified business |

For a review (App Review, "Request Advanced Access") Facebook wants a verified business, a video of how the
permission is used, and time. A board doesn't need it for posts and comments.

## Settings

PBX.INI, or pbxcfg as above:

    [Facebook]
    Enabled  = Yes
    Token    = (made by pbxface setup)
    NewFiles = Yes
    Badges   = Yes
    News     = Yes
    Comments = Yes
    Link     = https://bbs.example.com/
    Say      = Fri 18:00 The board is up tonight. Come and play!

| Key | Default | |
|---|---|---|
| `Enabled` | No | |
| `AppID` `AppSecret` | | only for `pbxface setup` |
| `Token` | | see above |
| `Page` | | only for the setup, when you have more than one: its name or address |
| `AskFirst` | No | Yes: the announcements wait for the sysop's approval too |
| `ApproveLevel` | 255 | who may approve, see comments and messages, and whose own posts don't wait. Blank, 0 or a slip counts as 255 |
| `NewFiles` `AreaLevel` `SkipAreas` `Badges` `NewDoors` `Time` `Say` | | as for [Bluesky](BLUESKY.md#settings), with their own switches |
| `News` | No | new lines of the board's news. They always wait for the sysop, who can change them first |
| `NewsFile` | `NEWS.TXT` | that file, in the DATA folder, or with its whole path. Colours, display codes and frames are left out |
| `Link` | | a web address; Facebook shows it as a card under each post |
| `Comments` | No | show the sysop new comments on the 25 newest posts |
| `Messages` | No | show the sysop new private messages to the Page |
| `Title` | the BBS name | |
| `Version` | v26.0 | of Facebook's interface. A version works for about two years |
| `Server` | `https://graph.facebook.com` | for tests |

* What is there when you switch something on isn't new and isn't announced.
* News: a post is offered when the file hasn't changed for ten minutes.
* Facebook and Bluesky know nothing of each other. What is on for both is posted on both.

## Menu function 105

| Data | |
|---|---|
| empty | the sysop looks at the posts that wait, or is told that there are none; everybody else writes one |
| `write` | writes one, the sysop too |
| `read` | the Page's newest posts, for everybody who may use the item |
| `answers` | the sysop: comments and private messages |
| `check` | only tells the sysop what waits, and when Facebook refuses something. For an automatic item in the sysop's menu |

A post can have 1500 characters in 25 lines. Otherwise it works as [function 103](BLUESKY.md#menu-function-103).
A theme can have a heading for `read`, `FACE_FEED.ANS`; without it prompt 918 is shown.

At `answers` the sysop has Reply, Hide, Done, Next, Previous and Quit. Done only takes it off this list. Replies go out as the Page
with the next run. PB-X reads comments, messages and the Page's posts every 15 minutes, and comments and messages of
the last seven days only. Facebook takes an answer to a private message only within 24 hours.

## When something goes wrong

* `pbxface status` says what waits and what the trouble is. `DATA\FACEBOOK\PBXFACE.LOG` says what happened. Tokens and secrets are never in it.
* **No answer from Facebook:** PB-X doesn't know then whether the post arrived. The next run but one looks for it on the Page, and only
  sends it when it isn't there. While the Page can't be read, it waits. So nothing is posted twice.
* **Facebook doesn't take a post or an answer:** it goes back to the sysop, with what Facebook said.
* **The token is refused:** this happens after you change your Facebook password, lose control of the Page or remove the app.
  PB-X waits six hours, or until there is a new token. Do steps 4 and 5 again.
* **Too many calls:** it waits an hour.
* An announcement that couldn't go out for three days is thrown away. At most five posts go out in one run.
* **Posts only you can see:** the app isn't published (step 6).

To take a post back, delete it on the Page. PB-X doesn't post it again.

## Files

All in `DATA\FACEBOOK`. Keep the folder in your backup.

| | |
|---|---|
| `Q\*.POST` | posts and answers that wait |
| `Q\*.IN` | comments and messages to look at |
| `SENT.TXT` | what went out. Keep it: with it PB-X knows its own posts |
| `SEEN.TXT` | comments and messages that were fetched |
| `FEED.TXT` | the Page's newest posts, for `105 read` |
| `PBXFACE.LOG` | what happened |
| `FILES.TXT` `DOORS.TXT` `BADGES.POS` `NEWS.TXT` `SAID.TXT` `DAILY.TXT` | as in `DATA\SOCIAL` |
| `STOP.TXT` `TROUBLE.TXT` | Facebook refused something: until when, and what it said |
