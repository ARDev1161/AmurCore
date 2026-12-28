#include <cassert>
#include <string>

#include "base.pb.h"
#include "map.pb.h"
#include "navigation.pb.h"
#include "rc_api_v2.pb.h"
#include "robot.pb.h"
#include "video.pb.h"

int main() {
  Robot::Controls legacy;
  legacy.mutable_basecontrol()->set_linearvelocity(48.0);
  legacy.mutable_basecontrol()->set_angularvelocity(-17.0);
  legacy.mutable_navcontrol()->mutable_go_to_pose()->mutable_pose()->set_x(2.0);
  legacy.mutable_video_config()->set_use_widget_size(true);

  std::string wire;
  assert(legacy.SerializeToString(&wire));
  Robot::Controls controls;
  assert(controls.ParseFromString(wire));
  assert(controls.basecontrol().linearvelocity() == 48.0);
  assert(controls.navcontrol().has_go_to_pose());
  assert(controls.video_config().use_widget_size());

  Robot::Sensors sensors;
  sensors.mutable_robot_info()->set_robot_id("robot-001");
  sensors.mutable_robot_info()->set_api_major(2);
  auto *capability = sensors.mutable_robot_info()->add_capabilities();
  capability->set_id("manual.velocity");
  capability->add_velocity_axes("linear.x");
  capability->add_velocity_axes("angular.z");
  sensors.mutable_navcontrolstatus()->set_status(Navigation::IN_PROGRESS);
  sensors.mutable_video_stream()->set_pipeline("udpsrc port=1234");

  assert(sensors.SerializeToString(&wire));
  Robot::Sensors restored;
  assert(restored.ParseFromString(wire));
  assert(restored.has_robot_info());
  assert(restored.robot_info().robot_id() == "robot-001");
  assert(restored.robot_info().capabilities(0).velocity_axes_size() == 2);
  assert(restored.navcontrolstatus().status() == Navigation::IN_PROGRESS);
  assert(restored.video_stream().pipeline() == "udpsrc port=1234");

  // v2 velocity is expressed in SI units, never legacy joystick ticks.
  rc::api::v2::Velocity velocity;
  velocity.mutable_linear()->set_x(0.125);
  velocity.mutable_linear()->set_y(-0.0625);
  velocity.mutable_linear()->set_z(0.03125);
  velocity.mutable_angular()->set_x(-0.375);
  velocity.mutable_angular()->set_y(0.625);
  velocity.mutable_angular()->set_z(-0.8125);
  velocity.set_frame_id("base_link");
  velocity.set_sequence(42);
  velocity.set_valid_for_ms(250);
  assert(velocity.SerializeToString(&wire));
  rc::api::v2::Velocity parsed_velocity;
  assert(parsed_velocity.ParseFromString(wire));
  assert(parsed_velocity.linear().x() == 0.125);
  assert(parsed_velocity.linear().y() == -0.0625);
  assert(parsed_velocity.linear().z() == 0.03125);
  assert(parsed_velocity.angular().x() == -0.375);
  assert(parsed_velocity.angular().y() == 0.625);
  assert(parsed_velocity.angular().z() == -0.8125);
  assert(parsed_velocity.frame_id() == "base_link");
  assert(parsed_velocity.sequence() == 42);
  assert(parsed_velocity.valid_for_ms() == 250);

  // RobotInfo is an additive Sensors field: the legacy telemetry survives
  // serialization alongside multiple robot-specific capability declarations.
  Robot::Sensors additive;
  additive.mutable_robot_info()->set_robot_id("robot-002");
  additive.mutable_robot_info()->set_display_name("Sim robot");
  additive.mutable_robot_info()->set_api_major(2);
  auto* manual = additive.mutable_robot_info()->add_capabilities();
  manual->set_id("manual.velocity");
  manual->add_velocity_axes("linear.x");
  manual->add_velocity_axes("angular.z");
  additive.mutable_robot_info()->add_capabilities()->set_id("navigation.nav2");
  additive.mutable_batterystate()->set_percentage(0.75);
  additive.mutable_navcontrolstatus()->set_status(Navigation::IN_PROGRESS);
  assert(additive.SerializeToString(&wire));
  Robot::Sensors decoded;
  assert(decoded.ParseFromString(wire));
  assert(decoded.robot_info().robot_id() == "robot-002");
  assert(decoded.robot_info().api_major() == 2);
  assert(decoded.robot_info().capabilities_size() == 2);
  assert(decoded.robot_info().capabilities(0).velocity_axes(0) == "linear.x");
  assert(decoded.robot_info().capabilities(0).velocity_axes(1) == "angular.z");
  assert(decoded.robot_info().capabilities(1).id() == "navigation.nav2");
  assert(decoded.batterystate().percentage() == 0.75);
  assert(decoded.navcontrolstatus().status() == Navigation::IN_PROGRESS);

  rc::api::v2::ChatMessage chat;
  chat.set_text("Are you there?");
  assert(chat.content_case() == rc::api::v2::ChatMessage::kText);
  chat.set_audio(std::string(8, '\0'));
  assert(chat.content_case() == rc::api::v2::ChatMessage::kAudio);

  Robot::Sensors chat_sensors;
  auto *reply = chat_sensors.add_chat();
  reply->set_message_id("r-1");
  reply->set_sender("robot");
  reply->set_text("goal");
  reply->set_detail(true);
  Robot::Sensors chat_decoded;
  assert(chat_decoded.ParseFromString(chat_sensors.SerializeAsString()));
  assert(chat_decoded.chat_size() == 1 && chat_decoded.chat(0).detail());

  Robot::Controls speech_controls;
  speech_controls.mutable_speech()->set_request_id("s-2");
  speech_controls.mutable_speech()->set_stop(true);
  Robot::Controls speech_decoded;
  assert(speech_decoded.ParseFromString(speech_controls.SerializeAsString()));
  assert(speech_decoded.speech().request_id() == "s-2" && speech_decoded.speech().stop());

  Robot::Controls audio_controls;
  audio_controls.mutable_audio()->set_enabled(true);
  Robot::Sensors audio_sensors;
  audio_sensors.mutable_audio()->set_streaming(true);
  audio_sensors.mutable_audio()->set_codec(rc::api::v2::AUDIO_CODEC_OPUS);
  audio_sensors.mutable_audio()->set_port(5602);
  Robot::Controls audio_controls_decoded;
  Robot::Sensors audio_sensors_decoded;
  assert(audio_controls_decoded.ParseFromString(audio_controls.SerializeAsString()));
  assert(audio_sensors_decoded.ParseFromString(audio_sensors.SerializeAsString()));
  assert(audio_controls_decoded.audio().enabled());
  assert(audio_sensors_decoded.audio().codec() == rc::api::v2::AUDIO_CODEC_OPUS &&
         audio_sensors_decoded.audio().port() == 5602);

  rc::api::v2::TaskStatus stage;
  stage.set_task_id("task1");
  stage.set_parent_id("task0");
  stage.set_state(rc::api::v2::TaskStatus::ACCEPTED);
  assert(stage.state() != rc::api::v2::TaskStatus::SUCCEEDED);

  return 0;
}
