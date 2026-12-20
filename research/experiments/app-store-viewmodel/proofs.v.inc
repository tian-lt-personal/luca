Definition installed_opens : Bool := is_launch (step_command (decide Installed PrimaryPressed)).
Definition installing_does_not_open : Bool :=
  match is_open (view_button (present (MakeModel (MakeAppInfo Notes Free Four) (Downloading P25)))) with
  | BFalse => BTrue
  | BTrue => BFalse
  end.

Example installed_opens_rocq : installed_opens = BTrue := eq_refl.
Example installing_does_not_open_rocq : installing_does_not_open = BTrue := eq_refl.

Fail Definition invalid_permission : OpenPermission (Downloading P25) := CanOpenInstalled.
Fail Definition invalid_launch_proof : installed_opens = BFalse := eq_refl.

Print Assumptions launch_policy.
Print Assumptions view_policy.
Print Assumptions progress_advances.
Print Assumptions no_open_while_downloading.
Print Assumptions app_preserved.
Print Assumptions installed_opens_rocq.
Print Assumptions installing_does_not_open_rocq.
