Definition observe_id (id : AppId) : nat :=
  match id with Notes => 0 | Sketch => 1 end.
Definition observe_price (price : Price) : nat :=
  match price with Free => 0 | Paid => 1 end.
Definition observe_rating (rating : Rating) : nat :=
  match rating with Unrated => 0 | One => 1 | Two => 2 | Three => 3 | Four => 4 | Five => 5 end.
Definition observe_progress (progress : Progress) : nat :=
  match progress with P0 => 0 | P25 => 1 | P50 => 2 | P75 => 3 | P100 => 4 end.
Definition observe_phase (state : Phase) : nat :=
  match state with
  | Ready => 0
  | Downloading progress => S (observe_progress progress)
  | Installed => 6
  | Failed => 7
  end.
Definition observe_command (command : Command) : nat :=
  match command with NoCommand => 0 | DownloadCommand => 1 | LaunchCommand => 2 end.
Definition observe_button (button : Button) : nat :=
  match button with InstallButton => 0 | WorkingButton => 1 | OpenButton => 2 | RetryButton => 3 end.
Definition observe_optional_progress (progress : Maybe Progress) : nat :=
  match progress with Absent _ => 0 | Present _ stage => S (observe_progress stage) end.
Definition observe_bool (value : Bool) : nat := match value with BFalse => 0 | BTrue => 1 end.

Definition observe_outcome (outcome : Outcome) : nat * nat * nat * nat * nat :=
  match outcome with
  | MakeOutcome (MakeModel (MakeAppInfo id price rating) state) command =>
      (observe_id id, observe_price price, observe_rating rating, observe_phase state, observe_command command)
  end.
Definition observe_view (view : View) : nat * nat * nat * nat * nat * nat :=
  match view with
  | MakeView (MakeAppInfo id price rating) button progress error =>
      (observe_id id, observe_price price, observe_rating rating,
       observe_button button, observe_optional_progress progress, observe_bool error)
  end.
